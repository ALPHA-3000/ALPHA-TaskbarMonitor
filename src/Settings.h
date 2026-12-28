// Settings and today's traffic, in %LOCALAPPDATA%\ALPHA-TaskbarMonitor\settings.ini or next to a portable program. Starting
// with Windows is an entry in the user's own Run key and nowhere else.
#pragma once

#include <windows.h>
#include <shlobj.h>

#include <string>

#include "Format.h"
#include "StoreStartup.h"

namespace Settings
{
constexpr wchar_t APP[] = L"ALPHA-TaskbarMonitor";
constexpr wchar_t RUN_KEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t APPROVED_KEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

inline std::wstring programPath()
{
    wchar_t path[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    return path;
}

// A settings.ini next to the program makes it portable: then everything stays in that folder.
inline const std::wstring& file()
{
    static const std::wstring path = [] {
        const std::wstring program = programPath();
        const std::wstring portable = program.substr(0, program.find_last_of(L'\\') + 1) + L"settings.ini";
        if (GetFileAttributesW(portable.c_str()) != INVALID_FILE_ATTRIBUTES)
            return portable;
        PWSTR folder = nullptr;
        std::wstring result;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)))
            result = std::wstring(folder) + L"\\" + APP;
        CoTaskMemFree(folder);
        CreateDirectoryW(result.c_str(), nullptr);
        return result + L"\\settings.ini";
    }();
    return path;
}
inline std::wstring read(const wchar_t* section, const wchar_t* key, const wchar_t* fallback)
{
    wchar_t text[256];
    GetPrivateProfileStringW(section, key, fallback, text, ARRAYSIZE(text), file().c_str());
    return text;
}

inline void write(const wchar_t* section, const wchar_t* key, const std::wstring& value)
{
    WritePrivateProfileStringW(section, key, value.c_str(), file().c_str());
}

// By default on the side without the clock. That is the left one, except in a mirrored taskbar, see Widget::mirrored().
inline bool onLeft(bool mirrored) { return read(L"Widget", L"Position", mirrored ? L"Right" : L"Left") != L"Right"; }
inline void setOnLeft(bool left) { write(L"Widget", L"Position", left ? L"Left" : L"Right"); }

// True once, on the first start.
inline bool firstStart()
{
    const bool first = read(L"Program", L"Started", L"0") == L"0";
    if (first)
        write(L"Program", L"Started", L"1");
    return first;
}

inline Options options()
{
    return {read(L"Widget", L"TemperatureUnit", L"Celsius") == L"Fahrenheit", read(L"Widget", L"ColorHighValues", L"1") != L"0",
        _wtoi(read(L"Widget", L"ChartSeconds", std::to_wstring(Options{}.chartSeconds).c_str()).c_str()), read(L"Widget", L"StretchCharts", L"0") != L"0",
        read(L"Widget", L"TopApps", L"1") != L"0"};
}
inline void setFahrenheit(bool on) { write(L"Widget", L"TemperatureUnit", on ? L"Fahrenheit" : L"Celsius"); }
inline void setColors(bool on) { write(L"Widget", L"ColorHighValues", on ? L"1" : L"0"); }
inline void setChartSeconds(int seconds) { write(L"Widget", L"ChartSeconds", std::to_wstring(seconds)); }
inline void setStretch(bool on) { write(L"Widget", L"StretchCharts", on ? L"1" : L"0"); }
inline void setApps(bool on) { write(L"Widget", L"TopApps", on ? L"1" : L"0"); }

// Free pixels at the end of the taskbar without the clock, at 100% scaling: room for the weather button of Windows.
inline int leftMargin() { return _wtoi(read(L"Widget", L"LeftMargin", L"160").c_str()); }

// The end of a thermal zone's name, such as THRM. Empty means the hottest zone.
inline std::wstring thermalZone() { return read(L"Temperature", L"ThermalZone", L""); }

// Quoted, as the Run key needs it.
inline std::wstring ownPath() { return L"\"" + programPath() + L"\""; }

// Started from inside a zip file: Windows unpacks it into the temporary folder, where it is gone later.
inline bool runsFromTemporaryFolder()
{
    wchar_t shortened[MAX_PATH * 4];
    wchar_t temporary[MAX_PATH * 4];
    GetTempPathW(ARRAYSIZE(shortened), shortened);
    if (GetLongPathNameW(shortened, temporary, ARRAYSIZE(temporary)) == 0)
        return false;
    return _wcsnicmp(programPath().c_str(), temporary, wcslen(temporary)) == 0;
}
// Also off when somebody switched the program off in the startup list of Windows, which keeps the entry.
inline bool startsWithWindows()
{
    if (StoreStartup::available())
        return StoreStartup::isOn();
    wchar_t value[MAX_PATH * 4]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, APP, RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS || _wcsicmp(value, ownPath().c_str()) != 0)
        return false;
    BYTE approved[12]{};
    size = sizeof(approved);
    return RegGetValueW(HKEY_CURRENT_USER, APPROVED_KEY, APP, RRF_RT_REG_BINARY, nullptr, approved, &size) != ERROR_SUCCESS || (approved[0] & 1) == 0;
}

inline void writeStartEntry()
{
    const std::wstring path = ownPath();
    RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP, REG_SZ, path.c_str(), static_cast<DWORD>((path.size() + 1) * sizeof(wchar_t)));
}

inline void setStartsWithWindows(bool on)
{
    if (StoreStartup::available())
        return StoreStartup::set(on);
    write(L"Program", L"StartWithWindows", on ? L"1" : L"0");
    RegDeleteKeyValueW(HKEY_CURRENT_USER, APPROVED_KEY, APP);
    if (on)
        writeStartEntry();
    else
        RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP);
}

// On unless it was switched off in the menu. Runs at every start, so that the entry follows a program that was moved.
inline void applyStartWithWindows()
{
    if (StoreStartup::available())
        return; // Its manifest has switched it on.
    if (!runsFromTemporaryFolder() && read(L"Program", L"StartWithWindows", L"1") != L"0")
        writeStartEntry();
}
inline DWORD systemSwitch(const wchar_t* key, const wchar_t* name, DWORD fallback)
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS ? value : fallback;
}

inline bool lightTaskbar()
{
    return systemSwitch(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", 0) != 0;
}

// "Animation effects" in the accessibility settings of Windows.
inline bool animations()
{
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on != FALSE;
}

constexpr wchar_t TASKBAR_KEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
inline bool taskbarIconsCentered() { return systemSwitch(TASKBAR_KEY, L"TaskbarAl", 1) != 0; }
inline bool weatherShown() { return systemSwitch(TASKBAR_KEY, L"TaskbarDa", 1) != 0; }
} // namespace Settings
