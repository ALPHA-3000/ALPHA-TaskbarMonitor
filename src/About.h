// The small "About" window: name, version, what the program does and the link to its page.
#pragma once

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <string>

#include "Drawing.h"
#include "Theme.h"
#include "Version.h"

class AboutWindow
{
public:
    // Opens the window in the middle of the monitor with the mouse, or brings the open one to the front.
    void show(HINSTANCE instance, const Theme& theme, bool activate = true)
    {
        colors = theme;
        if (window == nullptr)
            create(instance);
        const BOOL dark = theme.dark;
        DwmSetWindowAttribute(window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
        ShowWindow(window, activate ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
        if (activate)
            SetForegroundWindow(window);
        InvalidateRect(window, nullptr, FALSE);
    }

    void close()
    {
        if (window != nullptr)
            DestroyWindow(window);
    }

    HWND handle() const { return window; }

private:
    static constexpr DWORD STYLE = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    static constexpr const wchar_t* LINK_TEXT = L"github.com/ALPHA-3000/ALPHA-TaskbarMonitor";
    static constexpr const wchar_t* DESCRIPTION = L"CPU, memory and temperature in the taskbar.";
    static constexpr const wchar_t* TEXT_FONT = L"Segoe UI Variable Text"; // The system font for this size.

    // Sizes in pixels at 100% scaling.
    static constexpr int HEIGHT = 168;
    static constexpr int PADDING = 24;
    static constexpr int ICON = 48;
    static constexpr int TEXT_LEFT = PADDING + ICON + 18;
    static constexpr int TITLE_SIZE = 18;
    static constexpr int TEXT_SIZE = 13;

    int scaled(int pixels) const { return MulDiv(pixels, dpi, 96); }

    void create(HINSTANCE instance)
    {
        WNDCLASSW type{};
        type.lpfnWndProc = procedure;
        type.hInstance = instance;
        type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
        type.lpszClassName = L"AlphaTaskbarMonitorAbout";
        RegisterClassW(&type);
        POINT mouse{};
        GetCursorPos(&mouse);
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromPoint(mouse, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& area = monitor.rcWork;
        // Created on the right monitor first: only then its scaling is known.
        window = CreateWindowExW(0, type.lpszClassName, L"About", STYLE, area.left, area.top, 0, 0, nullptr, nullptr, instance, this);
        dpi = static_cast<int>(GetDpiForWindow(window));
        const SIZE size = outerSize();
        SetWindowPos(window, nullptr, (area.left + area.right - size.cx) / 2, (area.top + area.bottom - size.cy) / 2, size.cx, size.cy,
            SWP_NOZORDER | SWP_NOACTIVATE);
    }

    SIZE outerSize() const
    {
        const HDC dc = CreateCompatibleDC(nullptr);
        const HFONT font = createFont(dpi, FW_NORMAL, TEXT_SIZE, TEXT_FONT);
        const HGDIOBJ previous = SelectObject(dc, font);
        const int widest = (std::max)(textWidth(dc, LINK_TEXT), textWidth(dc, DESCRIPTION));
        SelectObject(dc, previous);
        DeleteObject(font);
        DeleteDC(dc);
        RECT outer{0, 0, scaled(TEXT_LEFT) + widest + scaled(PADDING), scaled(HEIGHT)};
        AdjustWindowRectExForDpi(&outer, STYLE, FALSE, 0, dpi);
        return {outer.right - outer.left, outer.bottom - outer.top};
    }

    void openLink() { ShellExecuteW(nullptr, L"open", PROJECT_URL, nullptr, nullptr, SW_SHOWNORMAL); }

    void paint()
    {
        PAINTSTRUCT job{};
        const HDC screen = BeginPaint(window, &job);
        RECT area{};
        GetClientRect(window, &area);
        const Canvas canvas((std::max)(1L, area.right), (std::max)(1L, area.bottom));
        const HBRUSH brush = CreateSolidBrush(colors.background);
        FillRect(canvas.dc, &area, brush);
        DeleteObject(brush);
        SetBkMode(canvas.dc, TRANSPARENT);

        const HICON icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, scaled(ICON), scaled(ICON), 0));
        if (icon != nullptr)
        {
            DrawIconEx(canvas.dc, scaled(PADDING), scaled(PADDING), icon, scaled(ICON), scaled(ICON), 0, nullptr, DI_NORMAL);
            DestroyIcon(icon);
        }

        const HFONT title = createFont(dpi, FW_SEMIBOLD, TITLE_SIZE, TEXT_FONT);
        const HFONT text = createFont(dpi, FW_NORMAL, TEXT_SIZE, TEXT_FONT);
        const HGDIOBJ previous = SelectObject(canvas.dc, title);
        const int left = scaled(TEXT_LEFT);
        const auto write = [&](int top, COLORREF color, const std::wstring& line) {
            SetTextColor(canvas.dc, color);
            ExtTextOutW(canvas.dc, left, scaled(top), 0, nullptr, line.c_str(), static_cast<UINT>(line.size()), nullptr);
        };
        write(PADDING - 4, colors.text, PRODUCT_NAME);
        SelectObject(canvas.dc, text);
        write(PADDING + 22, colors.label, L"Version " VERSION_TEXT);
        write(PADDING + 52, colors.text, DESCRIPTION);
        write(PADDING + 72, colors.text, L"Free and open source.");
        write(PADDING + 102, colors.link, LINK_TEXT);
        TEXTMETRICW metrics{};
        GetTextMetricsW(canvas.dc, &metrics);
        link = {left, scaled(PADDING + 102), left + textWidth(canvas.dc, LINK_TEXT), scaled(PADDING + 102) + metrics.tmHeight};
        const int line = scaled(PADDING + 102) + metrics.tmAscent + (std::max)(1, scaled(1));
        const RECT underline{link.left, line, link.right, line + (std::max)(1, scaled(1))};
        const HBRUSH linkBrush = CreateSolidBrush(colors.link);
        FillRect(canvas.dc, &underline, linkBrush);
        DeleteObject(linkBrush);

        BitBlt(screen, 0, 0, area.right, area.bottom, canvas.dc, 0, 0, SRCCOPY);
        SelectObject(canvas.dc, previous);
        DeleteObject(title);
        DeleteObject(text);
        EndPaint(window, &job);
    }

    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_PAINT:
            paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SETCURSOR:
        {
            POINT mouse{};
            GetCursorPos(&mouse);
            ScreenToClient(window, &mouse);
            if (LOWORD(lParam) != HTCLIENT)
                break;
            SetCursor(LoadCursorW(nullptr, PtInRect(&link, mouse) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        case WM_LBUTTONUP:
        {
            const POINT mouse{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (PtInRect(&link, mouse))
                openLink();
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE)
                DestroyWindow(window);
            else if (wParam == VK_RETURN)
                openLink();
            return 0;
        case WM_DPICHANGED:
        {
            dpi = HIWORD(wParam);
            const RECT& wanted = *reinterpret_cast<const RECT*>(lParam);
            const SIZE size = outerSize();
            SetWindowPos(window, nullptr, wanted.left, wanted.top, size.cx, size.cy, SWP_NOZORDER | SWP_NOACTIVATE);
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        }
        case WM_NCDESTROY:
        {
            const HWND gone = window;
            window = nullptr;
            SetWindowLongPtrW(gone, GWLP_USERDATA, 0);
            return DefWindowProcW(gone, message, wParam, lParam);
        }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
        {
            auto* created = static_cast<AboutWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            created->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }
        auto* self = reinterpret_cast<AboutWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        return self != nullptr ? self->handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    HWND window = nullptr;
    Theme colors = Themes::DARK;
    RECT link{};
    int dpi = 96;
};
