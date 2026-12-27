// ALPHA TaskbarMonitor: CPU, memory and temperature in the Windows 11 taskbar.
//
// A hidden window owns everything: it receives the new values from the sampling thread, the menu and the messages of
// Windows. The visible part is in Widget.h.
#include "Sampler.h" // First: it brings winsock2.h, which must come before windows.h.

#include "About.h"
#include "Settings.h"
#include "Version.h"
#include "Widget.h"

namespace
{
constexpr UINT WM_NEW_READINGS = WM_APP + 1;
constexpr UINT WM_INTRODUCE = WM_APP + 3;
constexpr wchar_t MAIN_CLASS[] = L"AlphaTaskbarMonitor";

enum Command
{
    COMMAND_LEFT = 1,
    COMMAND_RIGHT,
    COMMAND_CELSIUS,
    COMMAND_FAHRENHEIT,
    COMMAND_COLORS,
    COMMAND_START_WITH_WINDOWS,
    COMMAND_TASK_MANAGER,
    COMMAND_ABOUT,
    COMMAND_EXIT,
    COMMAND_STRETCH,
    COMMAND_PROGRAMS,
    COMMAND_NO_CHARTS // Followed by one for each of CHART_TIMES.
};

class Program
{
public:
    int run(HINSTANCE instance)
    {
        taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        WNDCLASSW type{};
        type.lpfnWndProc = procedure;
        type.hInstance = instance;
        type.lpszClassName = MAIN_CLASS;
        RegisterClassW(&type);
        window = CreateWindowExW(WS_EX_TOOLWINDOW, type.lpszClassName, L"ALPHA TaskbarMonitor", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
        if (window == nullptr)
            return 1;
        readTheme();
        Settings::applyStartWithWindows();
        StoreStartup::comeBackAfterUpdate();
        widget.initialize(instance, window, [this] { return sampler.charts(options); }, [this](bool on) { sampler.watchPrograms(on && options.programs); });
        sampler.start([target = window] { PostMessageW(target, WM_NEW_READINGS, 0, 0); });

        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return 0;
    }

private:
    void readTheme()
    {
        theme = Themes::current();
        Themes::applyToMenus(theme.dark);
    }

    void showMenu()
    {
        const bool left = Settings::onLeft();
        const bool centered = Settings::taskbarIconsCentered();
        const HMENU menu = CreatePopupMenu();
        const auto item = [&](UINT_PTR command, const wchar_t* text, UINT state = 0) { AppendMenuW(menu, MF_STRING | state, command, text); };
        const auto separator = [&] { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
        item(COMMAND_TASK_MANAGER, L"Open Task Manager");
        SetMenuDefaultItem(menu, COMMAND_TASK_MANAGER, FALSE); // Bold: what a double click does.
        separator();
        // With the taskbar icons on the left, only the right side has room.
        item(COMMAND_LEFT, L"Left Side", centered ? 0 : MF_GRAYED);
        item(COMMAND_RIGHT, L"Right Side");
        CheckMenuRadioItem(menu, COMMAND_LEFT, COMMAND_RIGHT, left && centered ? COMMAND_LEFT : COMMAND_RIGHT, MF_BYCOMMAND);
        separator();
        if (widget.hasTemperature())
        {
            item(COMMAND_CELSIUS, L"Celsius");
            item(COMMAND_FAHRENHEIT, L"Fahrenheit");
            CheckMenuRadioItem(menu, COMMAND_CELSIUS, COMMAND_FAHRENHEIT, options.fahrenheit ? COMMAND_FAHRENHEIT : COMMAND_CELSIUS, MF_BYCOMMAND);
            separator();
        }
        const HMENU times = CreatePopupMenu();
        AppendMenuW(times, MF_STRING, COMMAND_NO_CHARTS, L"Off");
        UINT command = COMMAND_NO_CHARTS;
        UINT chosen = COMMAND_NO_CHARTS;
        for (const ChartTime& time : CHART_TIMES)
        {
            AppendMenuW(times, MF_STRING, ++command, time.menu);
            if (time.seconds == options.chartSeconds)
                chosen = command;
        }
        CheckMenuRadioItem(times, COMMAND_NO_CHARTS, command, chosen, MF_BYCOMMAND);
        AppendMenuW(times, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(times, MF_STRING | (options.stretch ? MF_CHECKED : 0) | (chosen == COMMAND_NO_CHARTS ? MF_GRAYED : 0), COMMAND_STRETCH, L"Stretch");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(times), L"Charts");
        item(COMMAND_PROGRAMS, L"Show Top Programs", options.programs ? MF_CHECKED : 0);
        item(COMMAND_COLORS, L"Color High Values", options.colors ? MF_CHECKED : 0);
        item(COMMAND_START_WITH_WINDOWS, L"Start With Windows", Settings::startsWithWindows() ? MF_CHECKED : 0);
        separator();
        item(COMMAND_ABOUT, L"About");
        item(COMMAND_EXIT, L"Exit");

        POINT mouse{};
        GetCursorPos(&mouse);
        SetForegroundWindow(window); // Otherwise a click elsewhere does not close the menu.
        const int picked = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, mouse.x, mouse.y, window, nullptr);
        DestroyMenu(menu);
        execute(picked);
    }

    void execute(int command)
    {
        switch (command)
        {
        case COMMAND_LEFT:
        case COMMAND_RIGHT:
            Settings::setOnLeft(command == COMMAND_LEFT);
            refresh();
            break;
        case COMMAND_CELSIUS:
        case COMMAND_FAHRENHEIT:
            Settings::setFahrenheit(command == COMMAND_FAHRENHEIT);
            options = Settings::options();
            refresh();
            break;
        case COMMAND_COLORS:
            Settings::setColors(!options.colors);
            options = Settings::options();
            refresh();
            break;
        case COMMAND_START_WITH_WINDOWS:
            Settings::setStartsWithWindows(!Settings::startsWithWindows());
            break;
        case COMMAND_TASK_MANAGER:
            ShellExecuteW(nullptr, nullptr, L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case COMMAND_ABOUT:
            about.show(GetModuleHandleW(nullptr), theme);
            break;
        case COMMAND_EXIT:
            DestroyWindow(window);
            break;
        case COMMAND_STRETCH:
            Settings::setStretch(!options.stretch);
            options = Settings::options();
            break;
        case COMMAND_PROGRAMS:
            Settings::setPrograms(!options.programs);
            options = Settings::options();
            refresh();
            break;
        default:
            if (command >= COMMAND_NO_CHARTS)
            {
                Settings::setChartSeconds(command == COMMAND_NO_CHARTS ? 0 : CHART_TIMES[command - COMMAND_NO_CHARTS - 1].seconds);
                options = Settings::options();
            }
        }
    }

    void refresh() { widget.update(sampler.latest(), options, theme); }

    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == taskbarCreated) // Windows Explorer started again.
        {
            refresh();
            return 0;
        }
        switch (message)
        {
        case WM_NEW_READINGS:
            refresh();
            if (++readingCount >= 2 && !introduced && widget.placed()) // The first reading has no CPU usage yet.
            {
                introduced = true;
                if (Settings::firstStart())
                    widget.introduce({L"Starts With Windows", L"Right-Click for Options"});
            }
            return 0;
        case WM_INTRODUCE:
            widget.introduce({L"Right-Click for Options"});
            return 0;
        case WM_WIDGET_MENU:
            showMenu();
            return 0;
        case WM_SETTINGCHANGE:
        case WM_SYSCOLORCHANGE:
            readTheme();
            return 0;
        case WM_ENDSESSION:
            if (wParam) // Windows shuts down, or an installer wants to replace the program.
                DestroyWindow(window);
            return 0;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            sampler.stop();
            about.close();
            widget.destroy();
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            auto* created = static_cast<Program*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            created->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }
        auto* self = reinterpret_cast<Program*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        return self != nullptr ? self->handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    HWND window = nullptr;
    UINT taskbarCreated = 0;
    Theme theme = Themes::DARK;
    Options options = Settings::options();
    bool introduced = false;
    int readingCount = 0;
    Sampler sampler;
    Widget widget;
    AboutWindow about;
};
} // namespace

// "--exit": closes the running program and waits until it is gone. For the installer.
static int closeRunning()
{
    const HWND running = FindWindowW(MAIN_CLASS, nullptr);
    if (running == nullptr)
        return 0;
    DWORD id = 0;
    GetWindowThreadProcessId(running, &id);
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, id);
    PostMessageW(running, WM_CLOSE, 0, 0);
    const bool gone = process == nullptr || WaitForSingleObject(process, 5000) == WAIT_OBJECT_0;
    if (process != nullptr)
        CloseHandle(process);
    return gone ? 0 : 1;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    if (__argc > 1 && wcscmp(__wargv[1], L"--exit") == 0) // Not the whole line: Windows PowerShell adds a space to it.
        return closeRunning();
    CreateMutexW(nullptr, FALSE, L"Local\\AlphaTaskbarMonitor");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        // It runs already: show where.
        const HWND running = FindWindowW(MAIN_CLASS, nullptr);
        DWORD process = 0;
        GetWindowThreadProcessId(running, &process);
        AllowSetForegroundWindow(process);
        PostMessageW(running, WM_INTRODUCE, 0, 0);
        return 0;
    }
    static Program program;
    return program.run(instance);
}
