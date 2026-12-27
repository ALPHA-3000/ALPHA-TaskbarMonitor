// The program that uses most of the processor, and the one that uses most of the memory. A browser or an editor runs as many
// processes, so all of them with the same file name count together. Nothing of this is saved.
#pragma once

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Format.h"

class ProgramMeter
{
public:
    // Memory is there at once, the processor from the second call on.
    void read(TopPrograms& top)
    {
        if (!query())
        {
            top = {};
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(now - lastTime).count();
        const bool first = last.empty();
        const bool tooSoon = !first && seconds < LEAST_SECONDS; // Not enough for a fair share: keep the older reading.
        std::unordered_map<HANDLE, Usage> current;
        std::unordered_map<std::wstring_view, Program> programs;
        each([&](const Process& process) {
            if (process.id == nullptr)
                return; // The time in which the processor has nothing to do.
            const LONGLONG time = process.userTime + process.kernelTime;
            const auto before = last.find(process.id);
            const bool known = before != last.end() && before->second.created == process.created;
            current[process.id] = {process.created, time};
            Program& program = programs[{process.name, process.nameBytes / sizeof(wchar_t)}];
            program.id = process.id;
            program.memory += static_cast<double>(process.memory);
            program.time += static_cast<double>(known ? time - before->second.time : time);
        });

        const auto most = [&](double Program::*value) {
            return std::max_element(programs.begin(), programs.end(), [&](const auto& a, const auto& b) { return a.second.*value < b.second.*value; });
        };
        const auto memory = most(&Program::memory);
        if (memory == programs.end())
            return;
        top.memory = memory->second.memory;
        top.memoryName = nameOf(memory->second.id, memory->first);
        if (first)
        {
            top.cpu = NO_VALUE;
            top.cpuName.clear();
        }
        else if (!tooSoon)
        {
            const auto processor = most(&Program::time);
            const double all = seconds * TICKS_PER_SECOND * GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
            top.cpu = static_cast<int>(std::clamp(100 * processor->second.time / all, 0.0, 100.0) + 0.5);
            top.cpuName = nameOf(processor->second.id, processor->first);
        }
        if (!tooSoon)
        {
            last = std::move(current);
            lastTime = now;
        }
    }

    void forget() { last.clear(); }

private:
    static constexpr double LEAST_SECONDS = 0.25;
    static constexpr double TICKS_PER_SECOND = 1e7;

    // SYSTEM_PROCESS_INFORMATION, which winternl.h only describes in part. Task Manager uses the same, because it needs no
    // access to the processes themselves. The test compares it with the documented functions.
    struct Process
    {
        ULONG next; // Bytes to the next one, 0 at the end.
        ULONG threads;
        LONGLONG memory; // The private working set: what Task Manager shows as memory.
        ULONG hardFaults;
        ULONG mostThreads;
        ULONGLONG cycles;
        LONGLONG created;
        LONGLONG userTime;
        LONGLONG kernelTime;
        USHORT nameBytes;
        USHORT nameCapacity;
        const wchar_t* name;
        LONG priority;
        HANDLE id;
    };
    static_assert(offsetof(Process, name) == 64 && offsetof(Process, id) == 80);

    struct Usage
    {
        LONGLONG created; // Windows gives the number of an ended process to a new one.
        LONGLONG time;
    };

    struct Program
    {
        HANDLE id = nullptr; // Of any of its processes.
        double memory = 0;
        double time = 0;
    };

    bool query()
    {
        using Function = LONG(NTAPI*)(int, void*, ULONG, ULONG*);
        static const auto function = reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));
        constexpr int PROCESSES = 5;
        constexpr LONG TOO_SMALL = static_cast<LONG>(0xC0000004);
        if (function == nullptr)
            return false;
        for (int attempt = 0; attempt < 5; attempt++)
        {
            ULONG needed = 0;
            const LONG status = function(PROCESSES, buffer.data(), static_cast<ULONG>(buffer.size()), &needed);
            if (status != TOO_SMALL)
                return status == 0;
            buffer.resize(needed + 128 * 1024); // New processes may start in the meantime.
        }
        return false;
    }

    template <typename Visit>
    void each(const Visit& visit) const
    {
        for (const BYTE* at = buffer.data();;)
        {
            const Process& process = *reinterpret_cast<const Process*>(at);
            visit(process);
            if (process.next == 0)
                return;
            at += process.next;
        }
    }

    // The name that the program gives itself, as in Task Manager: "Google Chrome" for chrome.exe.
    std::wstring nameOf(HANDLE id, std::wstring_view file)
    {
        if (file == L"svchost.exe")
            return L"Windows Services"; // Else "Host Process for Windows Services".
        if (file == L"MsMpEng.exe")
            return L"Microsoft Defender"; // Else "Antimalware Service Executable".
        std::wstring path(1024, L'\0');
        DWORD size = static_cast<DWORD>(path.size());
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(id)));
        if (process == nullptr || !QueryFullProcessImageNameW(process, 0, path.data(), &size))
            size = 0;
        if (process != nullptr)
            CloseHandle(process);
        path.resize(size);
        std::wstring name;
        if (!path.empty())
        {
            const auto [known, isNew] = names.try_emplace(path);
            if (isNew)
                known->second = description(path);
            name = known->second;
        }
        if (name.empty())
            name = file;
        constexpr std::wstring_view ENDING = L".exe";
        if (name.size() > ENDING.size() && _wcsicmp(name.c_str() + name.size() - ENDING.size(), ENDING.data()) == 0)
            name.resize(name.size() - ENDING.size());
        return name;
    }

    static std::wstring description(const std::wstring& path)
    {
        DWORD ignored = 0;
        std::vector<BYTE> data(GetFileVersionInfoSizeW(path.c_str(), &ignored));
        if (data.empty() || !GetFileVersionInfoW(path.c_str(), 0, static_cast<DWORD>(data.size()), data.data()))
            return L"";
        struct Language
        {
            WORD language;
            WORD codePage;
        };
        const Language* language = nullptr;
        UINT size = 0;
        if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(const_cast<Language**>(&language)), &size) || size < sizeof(Language))
            return L"";
        wchar_t key[64];
        swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", language->language, language->codePage);
        const wchar_t* text = nullptr;
        if (!VerQueryValueW(data.data(), key, reinterpret_cast<void**>(const_cast<wchar_t**>(&text)), &size) || size == 0)
            return L"";
        const std::wstring found = text;
        const size_t start = found.find_first_not_of(L" \t\r\n");
        return start == std::wstring::npos ? L"" : found.substr(start, found.find_last_not_of(L" \t\r\n") + 1 - start);
    }

    std::vector<BYTE> buffer = std::vector<BYTE>(512 * 1024);
    std::unordered_map<HANDLE, Usage> last;
    std::chrono::steady_clock::time_point lastTime;
    std::map<std::wstring, std::wstring> names; // By the path of the program.
};
