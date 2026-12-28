// The tooltip above the widget: the product name, a line and two aligned columns, dark or light like the taskbar. The
// charts belong to it: they appear, move and disappear together with it.
#pragma once

#include <windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Charts.h"
#include "Drawing.h"
#include "Format.h"
#include "Version.h"

class Tooltip
{
public:
    void create(HINSTANCE instance, HWND closeTarget)
    {
        controller = closeTarget;
        WNDCLASSW type{};
        type.lpfnWndProc = procedure;
        type.hInstance = instance;
        type.lpszClassName = L"AlphaTaskbarMonitorTooltip";
        RegisterClassW(&type);
        window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, type.lpszClassName, L"", WS_POPUP,
            0, 0, 0, 0, nullptr, nullptr, instance, this);
        charts.create(instance, closeTarget);
        const int corners = 3; // DWMWCP_ROUNDSMALL
        DwmSetWindowAttribute(window, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corners, sizeof(corners));
    }

    bool visible() const { return IsWindowVisible(window) != FALSE; }
    bool pinned() const { return keepOpen; }

    void hide()
    {
        keepOpen = false;
        hint.clear();
        ShowWindow(window, SW_HIDE);
        charts.hide();
    }

    // Keeps the open tooltip until Esc or a click elsewhere. For that it takes the keyboard focus, as every flyout of
    // the taskbar does.
    void pin()
    {
        keepOpen = true;
        SetForegroundWindow(window);
    }

    // Muted lines below the values, until the tooltip closes.
    void setHint(std::vector<std::wstring> lines) { hint = std::move(lines); }
    HWND handle() const { return window; }
    std::vector<HWND> chartHandles() const { return charts.handles(); }

    // Centered above an area of the screen. "top" is the upper edge of the taskbar. Stretched, it stands at the edge of the
    // screen and the charts fill the rest.
    void show(const RECT& target, int top, int screenDpi, const Theme& theme, std::vector<TooltipRow> content, std::vector<Chart> chartContent = {}, bool stretch = false, bool animate = false)
    {
        anchor = target;
        anchorTop = top;
        stretched = stretch;
        animated = animate;
        colors = theme;
        if (screenDpi != dpi)
        {
            DeleteObject(font);
            DeleteObject(titleFont);
            font = createFont(screenDpi);
            titleFont = createFont(screenDpi, FW_SEMIBOLD);
            dpi = screenDpi;
        }
        DwmSetWindowAttribute(window, 34 /* DWMWA_BORDER_COLOR */, &colors.border, sizeof(colors.border));
        valueWidth = 0;
        update(std::move(content), std::move(chartContent));
    }

    struct Place
    {
        RECT tooltip;
        int charts; // How many have room.
    };

    // Where a tooltip of this size stands above the widget: centered, or at the edge of the screen when it is stretched or
    // when a small screen has no room for all charts otherwise. The last charts are left out when even that is not enough.
    static Place place(const RECT& target, int top, const RECT& screen, int dpi, SIZE size, int chartCount, bool stretched)
    {
        const int margin = MulDiv(Charts::GAP, dpi, 96);
        const int first = screen.left + margin;
        const int last = (std::max)(first, static_cast<int>(screen.right - margin - size.cx));
        const bool onLeft = target.left + target.right < screen.left + screen.right;
        const auto at = [&](int x) { return RECT{x, top - margin - size.cy, x + size.cx, top - margin}; };
        const RECT centered = at(std::clamp(static_cast<int>(target.left + target.right - size.cx) / 2, first, last));
        if (!stretched && Charts::howMany(centered, screen, dpi, chartCount) == chartCount)
            return {centered, chartCount};
        const RECT edge = at(onLeft ? first : last);
        const int room = Charts::howMany(edge, screen, dpi, chartCount);
        return {room > 0 ? edge : centered, room};
    }

    void update(std::vector<TooltipRow> content, std::vector<Chart> chartContent)
    {
        rows = std::move(content);
        const HDC dc = GetDC(window);
        const HGDIOBJ previous = SelectObject(dc, font);
        const int gap = scaled(COLUMN_GAP);
        int labelWidth = 0;
        for (const TooltipRow& row : rows)
        {
            labelWidth = (std::max)(labelWidth, textWidth(dc, row.label));
            const int width = row.detailWidth > 0 ? scaled(row.detailWidth) + textWidth(dc, row.room)
                : row.detail.empty()              ? textWidth(dc, row.value)
                                                  : textWidth(dc, row.detail) + textWidth(dc, row.room);
            valueWidth = (std::max)(valueWidth, width); // Only grows, so an open tooltip does not jitter.
        }
        SelectObject(dc, titleFont);
        int titleWidth = textWidth(dc, PRODUCT_NAME);
        SelectObject(dc, font);
        for (const std::wstring& line : hint)
            titleWidth = (std::max)(titleWidth, textWidth(dc, line));
        SelectObject(dc, previous);
        ReleaseDC(window, dc);

        // The longest label is free of the longest value, also when they are in different rows.
        const int width = 2 * scaled(PADDING_X) + (std::max)(labelWidth + gap + valueWidth, titleWidth);
        const int height = 2 * scaled(PADDING_Y) + headerHeight() + static_cast<int>(rows.size()) * scaled(ROW_HEIGHT)
            + (hint.empty() ? 0 : headerHeight() + (static_cast<int>(hint.size()) - 1) * scaled(ROW_HEIGHT));
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor);
        const Place found = place(anchor, anchorTop, monitor.rcMonitor, dpi, {width, height}, static_cast<int>(chartContent.size()), stretched);
        SetWindowPos(window, HWND_TOPMOST, found.tooltip.left, found.tooltip.top, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(window, nullptr, FALSE);
        UpdateWindow(window); // Before the charts: the tooltip is what the mouse asked for.
        chartContent.resize(found.charts);
        charts.show(found.tooltip, monitor.rcMonitor, dpi, colors, std::move(chartContent), stretched, animated);
    }

private:
    // Sizes in pixels at 100% scaling.
    static constexpr int ROW_HEIGHT = 17;
    static constexpr int COLUMN_GAP = 18;
    static constexpr int PADDING_X = 11;
    static constexpr int PADDING_Y = 8;
    static constexpr int LINE_ABOVE = 4; // Between the product name and the line.
    static constexpr int LINE_BELOW = 5;

    int scaled(int pixels) const { return MulDiv(pixels, dpi, 96); }
    int lineHeight() const { return (std::max)(1, scaled(1)); }
    int headerHeight() const { return scaled(ROW_HEIGHT) + scaled(LINE_ABOVE) + lineHeight() + scaled(LINE_BELOW); }

    void paint()
    {
        PAINTSTRUCT job{};
        const HDC screen = BeginPaint(window, &job);
        RECT area{};
        GetClientRect(window, &area);
        const Canvas canvas(area.right, area.bottom);
        const HGDIOBJ previous = SelectObject(canvas.dc, font);
        const HBRUSH brush = CreateSolidBrush(colors.background);
        FillRect(canvas.dc, &area, brush);
        DeleteObject(brush);
        SetBkMode(canvas.dc, TRANSPARENT);
        TEXTMETRICW metrics{};
        GetTextMetricsW(canvas.dc, &metrics);
        const int right = area.right - scaled(PADDING_X);
        int top = scaled(PADDING_Y) + (scaled(ROW_HEIGHT) - metrics.tmHeight) / 2;
        const auto write = [&](int x, const std::wstring& text) { ExtTextOutW(canvas.dc, x, top, 0, nullptr, text.c_str(), static_cast<UINT>(text.size()), nullptr); };
        SelectObject(canvas.dc, titleFont);
        SetTextColor(canvas.dc, colors.text);
        write(scaled(PADDING_X), PRODUCT_NAME);
        SelectObject(canvas.dc, font);
        const auto drawLine = [&](int lineTop) {
            const RECT line{scaled(PADDING_X), lineTop, right, lineTop + lineHeight()};
            const HBRUSH lineBrush = CreateSolidBrush(colors.label);
            FillRect(canvas.dc, &line, lineBrush);
            DeleteObject(lineBrush);
        };
        drawLine(scaled(PADDING_Y) + scaled(ROW_HEIGHT) + scaled(LINE_ABOVE));
        top += headerHeight();
        for (const TooltipRow& row : rows)
        {
            SetTextAlign(canvas.dc, TA_LEFT | TA_TOP);
            SetTextColor(canvas.dc, row.level == Level::Normal ? colors.label : colors.of(row.level)); // A high value colors its whole line.
            write(scaled(PADDING_X), row.label);
            SetTextAlign(canvas.dc, TA_RIGHT | TA_TOP);
            SetTextColor(canvas.dc, colors.of(row.level));
            write(right, row.value);
            const int detailRight = right - textWidth(canvas.dc, row.room);
            if (row.detailWidth == 0)
                write(detailRight, row.detail);
            else // Cut with three dots when it is too long.
            {
                RECT space{detailRight - scaled(row.detailWidth), top, detailRight, top + scaled(ROW_HEIGHT)};
                SetTextAlign(canvas.dc, TA_LEFT | TA_TOP);
                DrawTextW(canvas.dc, row.detail.c_str(), -1, &space, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
            top += scaled(ROW_HEIGHT);
        }
        if (!hint.empty())
        {
            const int below = scaled(PADDING_Y) + headerHeight() + static_cast<int>(rows.size()) * scaled(ROW_HEIGHT);
            drawLine(below + scaled(LINE_ABOVE));
            top += scaled(LINE_ABOVE) + lineHeight() + scaled(LINE_BELOW);
            SetTextAlign(canvas.dc, TA_LEFT | TA_TOP);
            SetTextColor(canvas.dc, colors.label);
            for (const std::wstring& line : hint)
            {
                write(scaled(PADDING_X), line);
                top += scaled(ROW_HEIGHT);
            }
        }
        BitBlt(screen, 0, 0, area.right, area.bottom, canvas.dc, 0, 0, SRCCOPY);
        SelectObject(canvas.dc, previous);
        EndPaint(window, &job);
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_NCCREATE)
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
        auto* self = reinterpret_cast<Tooltip*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        switch (message)
        {
        case WM_PAINT:
            self->paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && self->keepOpen)
                self->hide();
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE)
                self->hide();
            return 0;
        case WM_NCHITTEST:
            return self->keepOpen ? HTCLIENT : HTTRANSPARENT;
        case WM_CLOSE: // Asked to close from outside: that means the program.
            PostMessageW(self->controller, WM_CLOSE, 0, 0);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND window = nullptr;
    HWND controller = nullptr;
    HFONT font = nullptr;
    HFONT titleFont = nullptr;
    Charts charts;
    std::vector<TooltipRow> rows;
    RECT anchor{};
    int anchorTop = 0;
    bool stretched = false;
    bool animated = false;
    int dpi = 0;
    int valueWidth = 0; // With the detail.
    Theme colors = Themes::DARK;
    bool keepOpen = false;
    std::vector<std::wstring> hint;
};
