// Reads the values once a second on a thread of its own, so that a slow counter can never hold up the taskbar.
// Everything comes from Windows: no driver, no administrator rights, no internet access.
#pragma once

#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Format.h"
#include "History.h"
#include "Programs.h"
#include "Settings.h"

// A set of performance counters that are read together.
class CounterQuery
{
public:
    CounterQuery() { PdhOpenQueryW(nullptr, 0, &query); }
    ~CounterQuery() { PdhCloseQuery(query); }
    CounterQuery(const CounterQuery&) = delete;
    CounterQuery& operator=(const CounterQuery&) = delete;

    PDH_HCOUNTER add(const wchar_t* path)
    {
        PDH_HCOUNTER counter = nullptr;
        return PdhAddEnglishCounterW(query, path, 0, &counter) == ERROR_SUCCESS ? counter : nullptr;
    }

    void collect() { PdhCollectQueryData(query); }

    // False when there is no value, as for a rate before its second reading.
    static bool value(PDH_HCOUNTER counter, double& result)
    {
        PDH_FMT_COUNTERVALUE raw{};
        if (counter == nullptr || PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &raw) != ERROR_SUCCESS)
            return false;
        result = raw.doubleValue;
        return true;
    }

    // Calls back with the name and the value of every instance of a counter with "(*)".
    void each(PDH_HCOUNTER counter, const std::function<void(const std::wstring&, double)>& visit)
    {
        DWORD size = 0;
        DWORD count = 0;
        if (counter == nullptr || PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA))
            return;
        if (buffer.size() < size)
            buffer.resize(size);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
        if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items) != ERROR_SUCCESS)
            return;
        for (DWORD i = 0; i < count; i++)
            if (items[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)
                visit(items[i].szName, items[i].FmtValue.doubleValue);
    }

private:
    PDH_HQUERY query = nullptr;
    std::vector<unsigned char> buffer;
};

// Speed of the network, and the traffic of the day.
class NetworkMeter
{
public:
    NetworkMeter()
    {
        day = today();
        if (Settings::read(L"Traffic", L"Day", L"") == day)
        {
            upToday = _wtof(Settings::read(L"Traffic", L"Sent", L"0").c_str());
            downToday = _wtof(Settings::read(L"Traffic", L"Received", L"0").c_str());
        }
    }

    void read(Readings& now)
    {
        const std::wstring current = today();
        if (current != day)
        {
            day = current;
            upToday = 0;
            downToday = 0;
        }
        MIB_IF_TABLE2* table = nullptr;
        if (GetIfTable2(&table) != NO_ERROR)
            return;
        const ULONGLONG tick = GetTickCount64();
        std::map<ULONG64, std::pair<ULONG64, ULONG64>> seen;
        double up = 0;
        double down = 0;
        for (ULONG i = 0; i < table->NumEntries; i++)
        {
            const MIB_IF_ROW2& row = table->Table[i];
            // Real adapters only: a VPN or a virtual switch sends the same bytes through one of them again.
            if (!row.InterfaceAndOperStatusFlags.HardwareInterface || row.InterfaceAndOperStatusFlags.FilterInterface || row.OperStatus != IfOperStatusUp)
                continue;
            seen[row.InterfaceLuid.Value] = {row.OutOctets, row.InOctets};
            const auto before = previous.find(row.InterfaceLuid.Value);
            if (before == previous.end() || row.OutOctets < before->second.first || row.InOctets < before->second.second)
                continue; // New, or it started again from zero.
            up += static_cast<double>(row.OutOctets - before->second.first);
            down += static_cast<double>(row.InOctets - before->second.second);
        }
        FreeMibTable(table);
        const double seconds = lastTick == 0 ? 0 : (tick - lastTick) / 1000.0;
        previous = std::move(seen);
        lastTick = tick;
        upToday += up;
        downToday += down;
        now.up = seconds > 0 ? up / seconds : 0;
        now.down = seconds > 0 ? down / seconds : 0;
        now.upToday = upToday;
        now.downToday = downToday;
    }

    void save() const
    {
        Settings::write(L"Traffic", L"Day", day);
        Settings::write(L"Traffic", L"Sent", std::to_wstring(static_cast<unsigned long long>(upToday)));
        Settings::write(L"Traffic", L"Received", std::to_wstring(static_cast<unsigned long long>(downToday)));
    }

private:
    static std::wstring today()
    {
        SYSTEMTIME time{};
        GetLocalTime(&time);
        wchar_t text[16];
        swprintf_s(text, L"%04d-%02d-%02d", time.wYear, time.wMonth, time.wDay);
        return text;
    }

    std::map<ULONG64, std::pair<ULONG64, ULONG64>> previous;
    std::wstring day;
    double upToday = 0;
    double downToday = 0;
    ULONGLONG lastTick = 0;
};

class Sampler
{
public:
    ~Sampler() { stop(); }

    // Calls back on the sampling thread after every reading.
    void start(std::function<void()> changed)
    {
        stopped = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        watched = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        worker = std::thread([this, changed = std::move(changed)] { run(changed); });
    }

    void stop()
    {
        if (!worker.joinable())
            return;
        SetEvent(stopped);
        worker.join();
        CloseHandle(stopped);
        CloseHandle(watched);
    }

    // The programs are only read while this is on. It starts with a reading at once, because the share of the processor needs
    // two of them.
    void watchPrograms(bool on)
    {
        if (!watching.exchange(on) && on)
            SetEvent(watched);
    }

    Readings latest()
    {
        const std::lock_guard<std::mutex> guard(lock);
        return readings;
    }

    std::vector<Chart> charts(const Options& options)
    {
        const std::lock_guard<std::mutex> guard(lock);
        return history.charts(readings, options);
    }

private:
    static constexpr DWORD INTERVAL_MS = 1000;
    static constexpr int SLOW_EVERY = 2;    // The graphics card and the temperature, every 2 seconds.
    static constexpr int DRIVES_EVERY = 30; // How full the drives are.
    static constexpr int SAVE_EVERY = 300;  // Today's traffic, every 5 minutes and at the end.

    void run(const std::function<void()>& changed)
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        CounterQuery fast;
        const PDH_HCOUNTER performance = fast.add(L"\\Processor Information(_Total)\\% Processor Performance");
        const PDH_HCOUNTER frequency = fast.add(L"\\Processor Information(_Total)\\Processor Frequency");
        const PDH_HCOUNTER idle = fast.add(L"\\PhysicalDisk(*)\\% Idle Time");
        CounterQuery slow;
        const PDH_HCOUNTER engines = slow.add(L"\\GPU Engine(*)\\Utilization Percentage");
        const PDH_HCOUNTER thermal = slow.add(L"\\Thermal Zone Information(*)\\High Precision Temperature");
        const std::wstring wantedZone = Settings::thermalZone();
        NetworkMeter network;
        ProgramMeter programs;

        Readings now;
        now.cores = physicalCores();
        int round = 0;
        do
        {
            now.cpu = cpuUsage(now.cpu);
            readMemory(now);
            fast.collect();
            double percent = 0;
            double megahertz = 0;
            if (CounterQuery::value(performance, percent) && CounterQuery::value(frequency, megahertz))
                now.gigahertz = percent / 100 * megahertz / 1000;
            readDisks(now, fast, idle);
            if (round % SLOW_EVERY == 0)
            {
                slow.collect();
                now.gpu = gpuUsage(slow, engines);
                now.celsius = temperature(slow, thermal, wantedZone);
            }
            if (round % DRIVES_EVERY == 0)
                now.drives = readDrives();
            now.hidden = (std::max)(gpuLevel.add(Format::percentLevel(now.gpu)), diskLevel.add(Format::percentLevel(now.disk)));
            for (const Drive& drive : now.drives)
                now.hidden = (std::max)(now.hidden, Format::percentLevel(Format::percentFull(drive)));
            network.read(now);
            if (watching)
                programs.read(now.top);
            else
            {
                programs.forget();
                now.top = {};
            }
            {
                const std::lock_guard<std::mutex> guard(lock);
                readings = now;
                history.add(now, static_cast<long long>(GetTickCount64() / 1000));
            }
            changed();
            if (++round % SAVE_EVERY == 0)
                network.save();
        } while (waitForNext([&] {
            programs.read(now.top);
            {
                const std::lock_guard<std::mutex> guard(lock);
                readings.top = now.top;
            }
            changed();
        }));
        network.save();
    }

    // Until the next reading. False when the program ends.
    template <typename Look>
    bool waitForNext(const Look& look)
    {
        const HANDLE events[] = {stopped, watched};
        const ULONGLONG next = GetTickCount64() + INTERVAL_MS;
        for (;;)
        {
            const ULONGLONG tick = GetTickCount64();
            const DWORD reason = WaitForMultipleObjects(2, events, FALSE, tick < next ? static_cast<DWORD>(next - tick) : 0);
            if (reason != WAIT_OBJECT_0 + 1)
                return reason == WAIT_TIMEOUT;
            look();
        }
    }

    static int toPercent(double value) { return static_cast<int>(std::lround(std::clamp(value, 0.0, 100.0))); }

    int cpuUsage(int before)
    {
        FILETIME idle, kernel, user;
        if (!GetSystemTimes(&idle, &kernel, &user))
            return NO_VALUE;
        const auto ticks = [](const FILETIME& time) { return (static_cast<ULONGLONG>(time.dwHighDateTime) << 32) | time.dwLowDateTime; };
        const ULONGLONG free = ticks(idle);
        const ULONGLONG all = ticks(kernel) + ticks(user); // The kernel time contains the idle time.
        const ULONGLONG freeNow = free - lastFree;
        const ULONGLONG allNow = all - lastAll;
        const bool first = lastAll == 0;
        lastFree = free;
        lastAll = all;
        if (first || allNow == 0)
            return before;
        return toPercent(100.0 * (1.0 - static_cast<double>(freeNow) / static_cast<double>(allNow)));
    }

    static void readMemory(Readings& now)
    {
        MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
        if (!GlobalMemoryStatusEx(&memory))
            return;
        now.memoryTotal = static_cast<double>(memory.ullTotalPhys);
        now.memoryUsed = static_cast<double>(memory.ullTotalPhys - memory.ullAvailPhys);
        now.memory = static_cast<int>(memory.dwMemoryLoad);
    }

    // The value is the one of the busiest disk: an average would hide a busy disk behind a quiet one.
    static void readDisks(Readings& now, CounterQuery& query, PDH_HCOUNTER counter)
    {
        std::vector<Disk> disks;
        int busiest = NO_VALUE;
        query.each(counter, [&](const std::wstring& name, double idle) { // "0 C: D:"
            if (name.empty() || !iswdigit(name[0]))
                return; // "_Total".
            const size_t number = _wtoi(name.c_str());
            const size_t space = name.find(L' ');
            if (disks.size() <= number)
                disks.resize(number + 1);
            disks[number] = {space == std::wstring::npos ? L"Disk " + name : name.substr(space + 1), toPercent(100 - idle)};
            busiest = (std::max)(busiest, disks[number].busy);
        });
        if (busiest == NO_VALUE)
            return; // Keep the last values: there are none before the second reading.
        now.disks = std::move(disks);
        now.disk = busiest;
    }

    // Built-in and external disks. No USB sticks, network drives or cloud drives: Google Drive, for example, claims to be
    // a fixed disk, but only a real one is a "HarddiskVolume" of Windows.
    static std::vector<Drive> readDrives()
    {
        std::vector<Drive> drives;
        const DWORD letters = GetLogicalDrives();
        for (int i = 0; i < 26; i++)
        {
            const wchar_t letter = static_cast<wchar_t>(L'A' + i);
            const wchar_t name[] = {letter, L':', 0};
            const wchar_t root[] = {letter, L':', L'\\', 0};
            constexpr wchar_t REAL[] = L"\\Device\\HarddiskVolume";
            wchar_t device[MAX_PATH];
            ULARGE_INTEGER total{};
            ULARGE_INTEGER free{};
            if ((letters >> i & 1) && GetDriveTypeW(root) == DRIVE_FIXED && QueryDosDeviceW(name, device, ARRAYSIZE(device)) != 0
                && wcsncmp(device, REAL, wcslen(REAL)) == 0 && GetDiskFreeSpaceExW(root, nullptr, &total, &free) && total.QuadPart > 0)
                drives.push_back({letter, static_cast<double>(total.QuadPart - free.QuadPart), static_cast<double>(total.QuadPart)});
        }
        return drives;
    }

    // Like Task Manager: every program's share per engine added up, then the busiest engine.
    static int gpuUsage(CounterQuery& query, PDH_HCOUNTER counter)
    {
        std::map<std::wstring, double> engines;
        query.each(counter, [&](const std::wstring& name, double value) {
            const size_t engine = name.find(L"luid_"); // After "pid_1234_".
            if (engine != std::wstring::npos)
                engines[name.substr(engine)] += value;
        });
        if (engines.empty())
            return NO_VALUE;
        double busiest = 0;
        for (const auto& engine : engines)
            busiest = (std::max)(busiest, engine.second);
        return toPercent(busiest);
    }

    // The hottest zone. Many PCs also report zones that stand still at 20 or 28 degrees forever, so a zone counts only
    // once its value has moved. That is remembered, and the row is there at once after the next start.
    int temperature(CounterQuery& query, PDH_HCOUNTER counter, const std::wstring& wanted)
    {
        int hottest = NO_VALUE;
        query.each(counter, [&](const std::wstring& name, double tenthsOfKelvin) {
            if (!wanted.empty() && (name.size() < wanted.size() || _wcsicmp(name.c_str() + name.size() - wanted.size(), wanted.c_str()) != 0))
                return;
            const int celsius = static_cast<int>(std::lround(tenthsOfKelvin / 10 - 273.15));
            if (celsius <= 0 || celsius >= 150)
                return;
            const auto known = zones.try_emplace(name, Zone{celsius, Settings::read(L"MovingZones", name.c_str(), L"0") == L"1"}).first;
            if (!known->second.moves && celsius != known->second.first)
            {
                known->second.moves = true;
                Settings::write(L"MovingZones", name.c_str(), L"1");
            }
            if (known->second.moves)
                hottest = (std::max)(hottest, celsius);
        });
        return hottest;
    }

    static int physicalCores()
    {
        DWORD size = 0;
        GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &size);
        std::vector<unsigned char> buffer(size);
        const auto entry = [&](DWORD at) { return reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + at); };
        if (size == 0 || !GetLogicalProcessorInformationEx(RelationProcessorCore, entry(0), &size))
            return 0;
        int cores = 0;
        for (DWORD at = 0; at < size; at += entry(at)->Size)
            cores++;
        return cores;
    }

    struct Zone
    {
        int first;
        bool moves;
    };

    std::map<std::wstring, Zone> zones;
    std::thread worker;
    std::mutex lock;
    Readings readings;
    History history;
    HANDLE stopped = nullptr;
    HANDLE watched = nullptr;
    std::atomic<bool> watching = false;
    Format::Sustained gpuLevel;
    Format::Sustained diskLevel;
    ULONGLONG lastFree = 0;
    ULONGLONG lastAll = 0;
};
