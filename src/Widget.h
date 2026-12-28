// The window inside the taskbar. It is a child of the taskbar, so it moves, hides and disappears together with it.
#pragma once

#include <windows.h>
#include <windowsx.h>

#include <functional>

#include "Drawing.h"
#include "Format.h"
#include "Settings.h"
#include "Tooltip.h"

constexpr UINT WM_WIDGET_MENU = WM_APP + 2;

class Widget
{
public:
    // "source" makes the charts. It is only asked while they are visible. "watcher" hears whether somebody looks at the
    // tooltip, or is about to.
    void initialize(HINSTANCE module, HWND owner, std::function<std::vector<Chart>()> source, std::function<void(bool)> watcher)
    {
        charts = std::move(source);
        watch = std::move(watcher);
        instance = module;
        controller = owner;
        WNDCLASSW type{};
        type.style = CS_DBLCLKS;
        type.lpfnWndProc = procedure;
        type.hInstance = instance;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.lpszClassName = L"AlphaTaskbarMonitorWidget";
        RegisterClassW(&type);
        tooltip.create(instance, controller);
    }

    // Shows new values. Creates the window when there is none, as at the start and after a restart of Windows Explorer.
    void update(const Readings& now, const Options& chosen, const Theme& colors)
    {
        readings = now;
        options = chosen;
        theme = colors;
        watch(tooltip.visible() || (tracking && mouseInside()));
        if (!attach())
            return;
        place();
        redraw();
        if (tooltip.visible())
            tooltip.update(Format::tooltip(readings, options), charts());
    }

    void hideTooltip()
    {
        dismissed = true;
        tooltip.hide();
    }

    // Opens the tooltip by itself, with a line on how to go on. For the first start, and when the program is started a
    // second time because somebody is looking for it.
    void introduce(std::vector<std::wstring> hint)
    {
        if (window == nullptr || !IsWindowVisible(window))
            return;
        tooltip.setHint(std::move(hint));
        watch(true);
        dismissed = false;
        showTooltip();
        tooltip.pin();
    }

    // Arabic and Hebrew Windows mirror the taskbar: the clock is on the left, the weather on the right.
    static bool mirrored(HWND bar) { return bar != nullptr && (GetWindowLongW(bar, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0; }
    bool mirrored() const { return mirrored(taskbar); }

    // With the icons of the taskbar at its end instead of in the middle, only the side of the clock has room.
    static bool onLeft(bool mirrored) { return Settings::taskbarIconsCentered() ? Settings::onLeft(mirrored) : mirrored; }

    // The place on the screen: next to the clock and its icons, or at the other end, behind the weather button.
    static RECT place(const RECT& bar, const RECT& tray, SIZE size, int margin, bool left, bool mirrored)
    {
        const bool nextToTray = left == mirrored;
        const int x = left ? (nextToTray ? tray.right : bar.left + margin) : (nextToTray ? tray.left : bar.right - margin) - size.cx;
        const int y = bar.top + (bar.bottom - bar.top - size.cy) / 2;
        return {x, y, x + size.cx, y + size.cy};
    }

    // The same place inside of the taskbar. A mirrored one counts from the right.
    static RECT inside(HWND bar, RECT place)
    {
        MapWindowPoints(HWND_DESKTOP, bar, reinterpret_cast<POINT*>(&place), 2);
        return place;
    }

    bool hasTemperature() const { return readings.celsius != NO_VALUE; }
    bool placed() const { return window != nullptr && IsWindowVisible(window); }

    void destroy()
    {
        if (IsWindow(window))
            DestroyWindow(window);
        window = nullptr;
    }

private:
    static constexpr DWORD HOVER_MS = 400;

    bool attach()
    {
        if (window != nullptr && IsWindow(window))
            return true;
        tooltip.hide();
        tracking = false; // The window that would have heard the mouse leave is gone.
        taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (taskbar == nullptr)
            return false;
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE, L"AlphaTaskbarMonitorWidget", L"ALPHA TaskbarMonitor", WS_CHILD, 0, 0, 0, 0, taskbar,
            nullptr, instance, this);
        area = {};
        return window != nullptr;
    }

    bool mouseInside() const
    {
        POINT mouse{};
        RECT here{};
        return GetCursorPos(&mouse) && GetWindowRect(window, &here) && PtInRect(&here, mouse);
    }

    void place()
    {
        dpi = static_cast<int>(GetDpiForWindow(taskbar));
        const SIZE size = WidgetDrawing::size(dpi, readings, options);
        RECT bar{};
        GetWindowRect(taskbar, &bar);
        const bool left = onLeft(mirrored());
        RECT tray{};
        if (left == mirrored())
        {
            const HWND notifications = FindWindowExW(taskbar, nullptr, L"TrayNotifyWnd", nullptr);
            if (notifications == nullptr || !GetWindowRect(notifications, &tray) || tray.right <= tray.left)
                return;
        }
        const int margin = MulDiv(2 + (Settings::weatherShown() ? Settings::leftMargin() : 0), dpi, 96);
        const RECT wanted = inside(taskbar, place(bar, tray, size, margin, left, mirrored()));
        if (EqualRect(&wanted, &area) && IsWindowVisible(window))
            return;
        area = wanted;
        SetWindowPos(window, HWND_TOP, area.left, area.top, size.cx, size.cy, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    void redraw()
    {
        SIZE size{area.right - area.left, area.bottom - area.top};
        if (size.cx <= 0)
            return;
        Canvas canvas(size.cx, size.cy);
        WidgetDrawing::draw(canvas, readings, options, dpi, theme);
        POINT origin{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(window, nullptr, nullptr, &size, canvas.dc, &origin, 0, &blend, ULW_ALPHA);
    }

    void showTooltip()
    {
        if (dismissed)
            return;
        RECT target{};
        RECT bar{};
        GetWindowRect(window, &target);
        GetWindowRect(taskbar, &bar);
        tooltip.show(target, bar.top, dpi, theme, Format::tooltip(readings, options), charts(), options.stretch, Settings::animations());
    }

    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_MOUSEMOVE:
            if (!tracking)
            {
                TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_HOVER | TME_LEAVE, window, HOVER_MS};
                tracking = TrackMouseEvent(&track) != FALSE;
                watch(true);
            }
            return 0;
        case WM_MOUSEHOVER:
            showTooltip();
            return 0;
        case WM_MOUSELEAVE:
            tracking = false;
            dismissed = false;
            if (!tooltip.pinned())
                tooltip.hide();
            return 0;
        case WM_LBUTTONDOWN:
            if (tooltip.pinned())
                hideTooltip();
            else
            {
                dismissed = false;
                if (!tooltip.visible())
                    showTooltip();
                tooltip.pin();
            }
            return 0;
        case WM_RBUTTONDOWN:
            hideTooltip();
            return 0;
        case WM_LBUTTONDBLCLK:
            hideTooltip();
            ShellExecuteW(nullptr, nullptr, L"taskmgr.exe", nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        case WM_RBUTTONUP:
            PostMessageW(controller, WM_WIDGET_MENU, 0, 0);
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            auto* created = static_cast<Widget*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            created->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }
        auto* self = reinterpret_cast<Widget*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        return self != nullptr ? self->handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    HINSTANCE instance = nullptr;
    HWND controller = nullptr;
    HWND taskbar = nullptr;
    HWND window = nullptr;
    Tooltip tooltip;
    std::function<std::vector<Chart>()> charts;
    std::function<void(bool)> watch;
    Readings readings;
    Options options;
    RECT area{};
    int dpi = 96;
    Theme theme = Themes::DARK;
    bool tracking = false;
    bool dismissed = false;
};
