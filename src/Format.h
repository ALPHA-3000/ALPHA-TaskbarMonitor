// The values, and how they are written.
#pragma once

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

constexpr int NO_VALUE = -1;

enum class Level
{
    Normal,
    High,    // Amber.
    Critical // Red.
};

struct Drive
{
    wchar_t letter;
    double used;  // Bytes.
    double total; // Bytes.
};

// A physical disk, which can hold several drives.
struct Disk
{
    std::wstring name; // "C: D:", or "Disk 1" without a drive letter.
    int busy = NO_VALUE;
};

// The programs that use the most. All processes of a program count together.
struct TopPrograms
{
    std::wstring cpuName;
    int cpu = NO_VALUE; // Percent of the whole processor, as the value of the CPU itself.
    std::wstring memoryName;
    double memory = 0; // Bytes.
};

struct Readings
{
    int cpu = NO_VALUE;     // Percent, as all the values below unless noted.
    int memory = NO_VALUE;
    int gpu = NO_VALUE;
    int disk = NO_VALUE;    // How busy the busiest disk is, not how full.
    std::vector<Disk> disks; // By their number in Windows.
    std::vector<Drive> drives;
    int celsius = NO_VALUE; // Stays NO_VALUE on a PC that reports no temperature.
    int cores = 0;          // Physical cores, not threads.
    double gigahertz = 0;   // Average of all cores.
    double memoryUsed = 0;  // Bytes.
    double memoryTotal = 0; // Bytes.
    double up = 0;          // Bytes per second.
    double down = 0;        // Bytes per second.
    double upToday = 0;     // Bytes since midnight.
    double downToday = 0;   // Bytes since midnight.
    TopPrograms top;        // Only while the tooltip is open.
    Level hidden = Level::Normal; // The highest level among the values that only the tooltip shows.
};

// What the user can choose about the way values are shown.
struct Options
{
    bool fahrenheit = false;
    bool colors = true;
    int chartSeconds = 60; // One of CHART_TIMES, or 0 for no charts.
    bool stretch = false;  // Tooltip and charts together as wide as the screen.
    bool programs = true;  // The programs that use the most, in the tooltip.
};

// The widest value of a kind and the gap to the detail on its left, which therefore never moves.
constexpr wchar_t PERCENT_ROOM[] = L"100% ";
constexpr wchar_t SPEED_ROOM[] = L"99.9 MB/s  ";
constexpr int NAME_WIDTH = 112; // For the name of a program, in pixels at 100% scaling. A longer one is cut.

struct TooltipRow
{
    std::wstring label;
    std::wstring value;
    Level level = Level::Normal;
    std::wstring detail; // Left of the value, always at the same place, however many digits that has.
    const wchar_t* room = PERCENT_ROOM;
    int detailWidth = 0; // In pixels at 100% scaling, for a detail of any length. 0 means as wide as its text.
};

namespace Format
{
// Compared with the whole number on the screen, so that a color never contradicts the number next to it.
inline Level percentLevel(int percent) { return percent > 90 ? Level::Critical : percent > 80 ? Level::High : Level::Normal; }

// No amber: processors work at 80 to 95 degrees under load by design. Windows does not tell the limit of the processor
// without administrator rights; AMD and Intel name 100 degrees or a little more for most of theirs.
inline Level temperatureLevel(int celsius) { return celsius >= 100 ? Level::Critical : Level::Normal; }

inline int temperature(int celsius, const Options& options)
{
    return celsius == NO_VALUE || !options.fahrenheit ? celsius : (celsius * 9 + 2) / 5 + 32;
}

inline int percentFull(const Drive& drive) { return static_cast<int>(100 * drive.used / drive.total + 0.5); }

// The level that a restless value has kept for ten readings, so that a short peak does not count.
class Sustained
{
public:
    Level add(Level level)
    {
        recent[next++ % COUNT] = level;
        return *std::min_element(std::begin(recent), std::end(recent));
    }

private:
    static constexpr int COUNT = 10;
    Level recent[COUNT]{};
    unsigned next = 0;
};

// Three digits at most: 5.05, 21.9, 126.
inline std::wstring number(double value)
{
    wchar_t text[32];
    swprintf_s(text, value < 9.995 ? L"%.2f" : value < 99.95 ? L"%.1f" : L"%.0f", value);
    return text;
}

inline std::wstring bytes(double count, const wchar_t* suffix = L"")
{
    constexpr const wchar_t* UNITS[] = {L" KB", L" MB", L" GB", L" TB"};
    double value = count / 1024;
    int unit = 0;
    while (value >= 999.5 && unit < 3)
    {
        value /= 1024;
        unit++;
    }
    return number(value) + UNITS[unit] + suffix;
}

// "610 / 924 GB", both in the unit of the total.
inline std::wstring share(double used, double total)
{
    constexpr double GB = 1024.0 * 1024 * 1024;
    const bool large = total / GB >= 999.5;
    const double unit = large ? 1024 * GB : GB;
    return number(used / unit) + L" / " + number(total / unit) + (large ? L" TB" : L" GB");
}

inline std::wstring whole(int value, const wchar_t* unit)
{
    return value == NO_VALUE ? L"--" : std::to_wstring(value) + unit;
}

// "16x 3.0GHz", or nothing when the clock cannot be read.
inline std::wstring clock(int cores, double gigahertz)
{
    if (gigahertz <= 0)
        return L"";
    wchar_t text[32];
    swprintf_s(text, L"%.1fGHz", gigahertz);
    return (cores > 0 ? std::to_wstring(cores) + L"x " : L"") + text;
}

inline std::vector<TooltipRow> tooltip(const Readings& now, const Options& options)
{
    std::vector<TooltipRow> rows{
        {L"CPU:", whole(now.cpu, L"%"), percentLevel(now.cpu), clock(now.cores, now.gigahertz)},
        {L"GPU:", whole(now.gpu, L"%"), percentLevel(now.gpu)},
        {L"Memory:", whole(now.memory, L"%"), percentLevel(now.memory), share(now.memoryUsed, now.memoryTotal)},
    };
    if (now.celsius != NO_VALUE)
        rows.push_back({L"Temperature:", whole(temperature(now.celsius, options), options.fahrenheit ? L"\u00B0F" : L"\u00B0C"), temperatureLevel(now.celsius)});
    rows.push_back({L"Disk Activity:", whole(now.disk, L"%"), percentLevel(now.disk)});
    for (const Drive& drive : now.drives)
    {
        const int full = percentFull(drive);
        rows.push_back({std::wstring(L"Disk ") + drive.letter + L":", whole(full, L"%"), percentLevel(full), share(drive.used, drive.total)});
    }
    rows.push_back({L"Traffic:", bytes(now.upToday + now.downToday)});
    rows.push_back({L"Upload:", bytes(now.up, L"/s"), Level::Normal, bytes(now.upToday), SPEED_ROOM});
    rows.push_back({L"Download:", bytes(now.down, L"/s"), Level::Normal, bytes(now.downToday), SPEED_ROOM});
    if (options.programs)
    {
        rows.push_back({L"Top CPU:", whole(now.top.cpu, L"%"), Level::Normal, now.top.cpuName, SPEED_ROOM, NAME_WIDTH});
        rows.push_back({L"Top Memory:", now.top.memory > 0 ? bytes(now.top.memory) : L"--", Level::Normal, now.top.memoryName, SPEED_ROOM, NAME_WIDTH});
    }
    if (!options.colors)
        for (TooltipRow& row : rows)
            row.level = Level::Normal;
    return rows;
}
} // namespace Format
