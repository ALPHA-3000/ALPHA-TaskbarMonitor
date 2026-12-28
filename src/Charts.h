// The charts next to the tooltip: tiles with the last minutes of every value, or up to an hour.
#pragma once

#include <windows.h>
#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "Drawing.h"
#include "Format.h"
#include "History.h"

class Charts
{
public:
    // Sizes in pixels at 100% scaling.
    static constexpr int LEAST_WIDTH = 150; // Of a tile: room for "Download" and the longest speed.
    static constexpr int GAP = 8; // Around every tile, the tooltip included: to the next one, the taskbar and the edges of the screen.
    static constexpr int PADDING_X = 11;
    static constexpr int KEY_WIDTH = 8;
    static constexpr int KEY_GAP = 5;
    // The wave, see advance(). With the time until the mouse is noticed and the tooltip is there, both take about 0.2 seconds.
    static constexpr int OPEN_MS = 132;
    static constexpr int CLOSE_MS = 180;

    void create(HINSTANCE module, HWND closeTarget)
    {
        instance = module;
        controller = closeTarget;
        WNDCLASSW type{};
        type.lpfnWndProc = procedure;
        type.hInstance = instance;
        type.lpszClassName = CLASS;
        RegisterClassW(&type);
        for (int i = 0; i < USUAL_COUNT; i++) // Now, so that the first opening is as fast as the later ones.
            windows.push_back(createTile());
    }

    // Closes the charts the way they opened: at once, or one after the other.
    void hide()
    {
        if (!open)
            return;
        open = false;
        startWave();
        advance();
    }

    // The windows of the charts that are in use.
    std::vector<HWND> handles() const { return {windows.begin(), windows.begin() + steps.size()}; }

    // How many steps of the wave are done after this time. It takes as long for a few charts as for many.
    static int reached(ULONGLONG elapsed, int last, bool opening)
    {
        const ULONGLONG whole = opening ? OPEN_MS : CLOSE_MS;
        return static_cast<int>((std::min)(elapsed, whole) * last / whole);
    }

    // One row beside the tooltip, on the side with more room and as high as the tooltip. The tiles are squares, or
    // narrower when the screen needs it. On a small screen they are half as high, in two rows. Stretched, they fill the
    // screen up to its edge.
    static std::vector<RECT> layout(const RECT& tooltip, const RECT& screen, int dpi, int count, bool stretched)
    {
        const int gap = MulDiv(GAP, dpi, 96);
        const int roomLeft = tooltip.left - screen.left - 2 * gap;
        const int roomRight = screen.right - tooltip.right - 2 * gap;
        const bool right = roomRight >= roomLeft;
        const int room = right ? roomRight : roomLeft;
        const int square = tooltip.bottom - tooltip.top;
        int columns = (std::max)(1, count);
        int height = square;
        if ((room + gap) / columns - gap < MulDiv(LEAST_WIDTH, dpi, 96))
        {
            columns = (columns + 1) / 2;
            height = (height - gap) / 2;
        }
        // With one gap more than needed, every tile is an equal part of the whole. That way the last one ends exactly at the edge.
        const int whole = (stretched ? room : (std::min)(room, columns * (square + gap) - gap)) + gap;
        const int first = right ? tooltip.right + gap : tooltip.left - whole;
        std::vector<RECT> tiles;
        for (int i = 0; i < count; i++)
        {
            const int column = i % columns;
            const int top = tooltip.top + i / columns * (height + gap);
            tiles.push_back({first + whole * column / columns, top, first + whole * (column + 1) / columns - gap, top + height});
        }
        return tiles;
    }

    // How many of the charts are wide enough to read next to a tooltip at this place. None on a very small screen.
    static int howMany(const RECT& tooltip, const RECT& screen, int dpi, int count)
    {
        const auto readable = [&](const RECT& tile) { return tile.right - tile.left >= MulDiv(LEAST_WIDTH, dpi, 96); };
        for (; count > 0; count--)
        {
            const std::vector<RECT> tiles = layout(tooltip, screen, dpi, count, false);
            if (std::all_of(tiles.begin(), tiles.end(), readable))
                break;
        }
        return count;
    }

    // When each tile opens and closes: 1 for the one next to the tooltip, then one column after the other.
    static std::vector<int> order(const RECT& tooltip, const std::vector<RECT>& tiles)
    {
        const auto distance = [&](const RECT& tile) { return std::abs(tile.left - tooltip.left); };
        std::vector<int> result;
        for (const RECT& tile : tiles)
            result.push_back(1 + static_cast<int>(std::count_if(tiles.begin(), tiles.end(), [&](const RECT& other) { return other.top == tiles[0].top && distance(other) < distance(tile); })));
        return result;
    }

    // Opens the charts, or updates the open ones. Animated, they open and later close one after the other.
    void show(const RECT& tooltip, const RECT& screen, int screenDpi, const Theme& theme, std::vector<Chart> content, bool stretched, bool animate)
    {
        charts = std::move(content);
        colors = theme;
        if (screenDpi != dpi)
        {
            DeleteObject(font);
            DeleteObject(titleFont);
            font = createFont(screenDpi);
            titleFont = createFont(screenDpi, FW_SEMIBOLD);
            dpi = screenDpi;
        }
        const int count = static_cast<int>(charts.size());
        while (static_cast<int>(windows.size()) < count)
            windows.push_back(createTile());
        const std::vector<RECT> tiles = layout(tooltip, screen, dpi, count, stretched);
        steps = order(tooltip, tiles);
        const bool opening = !open;
        HDWP moves = BeginDeferWindowPos(static_cast<int>(windows.size()));
        for (int i = 0; i < static_cast<int>(windows.size()); i++)
        {
            const HWND window = windows[i];
            if (i >= count) // There were more before.
            {
                moves = DeferWindowPos(moves, window, nullptr, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                continue;
            }
            if (opening)
                DwmSetWindowAttribute(window, 34 /* DWMWA_BORDER_COLOR */, &colors.border, sizeof(colors.border));
            const RECT& tile = tiles[i];
            moves = DeferWindowPos(moves, window, HWND_TOPMOST, tile.left, tile.top, tile.right - tile.left, tile.bottom - tile.top, SWP_NOACTIVATE);
            InvalidateRect(window, nullptr, FALSE);
        }
        EndDeferWindowPos(moves);
        if (opening)
        {
            open = true;
            animated = animate;
            startWave();
        }
        advance();
    }

private:
    static constexpr int USUAL_COUNT = 6;
    static constexpr UINT_PTR WAVE_TIMER = 1;

    static constexpr wchar_t CLASS[] = L"AlphaTaskbarMonitorChart";
    static constexpr int ROW_HEIGHT = 17;
    static constexpr int PADDING_Y = 8;
    static constexpr int PLOT_TOP = 8; // Below the text.
    static constexpr int PEAK_HEIGHT = 22; // Of the text inside the traffic chart. Its lines stay below that.
    static constexpr double LINE_WIDTH = 1.5;
    static constexpr double FILL = 0.22; // Opacity of the area below the line.

    int scaled(int pixels) const { return MulDiv(pixels, dpi, 96); }

    void startWave()
    {
        waveStart = GetTickCount64();
        if (animated && !windows.empty())
            SetTimer(windows[0], WAVE_TIMER, USER_TIMER_MINIMUM, nullptr);
    }

    // Opens or closes the tiles that the wave has reached. When the mouse comes back while they close, those that are still
    // there simply stay.
    void advance()
    {
        const int last = steps.empty() ? 0 : *std::max_element(steps.begin(), steps.end());
        const int step = animated ? reached(GetTickCount64() - waveStart, last, open) : last;
        bool finished = true;
        std::vector<HWND> changed;
        for (size_t i = 0; i < steps.size(); i++)
        {
            if (steps[i] > step)
                finished = false;
            else if ((IsWindowVisible(windows[i]) != FALSE) != open)
                changed.push_back(windows[i]);
        }
        if (!changed.empty())
        {
            HDWP moves = BeginDeferWindowPos(static_cast<int>(changed.size()));
            for (const HWND window : changed)
                moves = DeferWindowPos(moves, window, nullptr, 0, 0, 0, 0, (open ? SWP_SHOWWINDOW : SWP_HIDEWINDOW) | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            EndDeferWindowPos(moves);
            for (const HWND window : changed)
                UpdateWindow(window); // Paints now, so that no empty tile is seen.
        }
        if (finished && !windows.empty())
            KillTimer(windows[0], WAVE_TIMER);
    }

    HWND createTile()
    {
        const HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, CLASS, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
        const int corners = 3; // DWMWCP_ROUNDSMALL
        DwmSetWindowAttribute(window, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corners, sizeof(corners));
        return window;
    }

    static void blend(DWORD& pixel, COLORREF color, double share)
    {
        const auto channel = [&](int shift, BYTE over) { return static_cast<DWORD>(std::lround((pixel >> shift & 255) * (1 - share) + over * share)) << shift; };
        pixel = channel(16, GetRValue(color)) | channel(8, GetGValue(color)) | channel(0, GetBValue(color));
    }

    // Blue for the first line. The others only appear next to it.
    COLORREF toneOf(int tone) const
    {
        const auto muted = [&](COLORREF color) {
            return RGB((GetRValue(color) + GetRValue(colors.background)) / 2, (GetGValue(color) + GetGValue(colors.background)) / 2, (GetBValue(color) + GetBValue(colors.background)) / 2);
        };
        return tone == 0 ? colors.link : tone == 1 ? colors.text : muted(tone == 2 ? colors.link : colors.text);
    }

    // A line with smooth edges, which GDI cannot draw, and the area below it. The newest value is at the right edge. The
    // line shows the peaks and the area the average, which differ when a point stands for more than a second.
    void drawLine(const Canvas& canvas, const RECT& plot, const Chart& chart, const ChartLine& line) const
    {
        const int count = static_cast<int>(line.heights.size());
        const double step = static_cast<double>(plot.right - plot.left) / (count - 1);
        const double tall = plot.bottom - plot.top;
        const double half = LINE_WIDTH * dpi / 96 / 2;
        const int reach = 1 + static_cast<int>((half + 0.5) / step); // How many segments away the line can still touch a pixel.
        const COLORREF color = toneOf(line.tone);
        const auto x = [&](int i) { return plot.right - (count - 1 - i) * step; };
        const auto y = [&](int i) { return plot.bottom - line.heights[i] * tall; };
        const auto drawn = [&](int i) { return i >= 0 && i + 1 < count && line.heights[i] >= 0 && line.heights[i + 1] >= 0; };
        for (int column = plot.left; column < plot.right; column++)
        {
            const double across = column + 0.5;
            const int segment = count - 2 - static_cast<int>((plot.right - across) / step);
            double top = plot.bottom;
            for (int i = segment - reach; i <= segment + reach; i++)
                if (drawn(i))
                    top = (std::min)({top, y(i), y(i + 1)});
            for (int row = (std::max)(0, static_cast<int>(top - half) - 1); row < plot.bottom; row++)
            {
                const double below = row + 0.5;
                DWORD& pixel = canvas.pixels[row * canvas.width + column];
                if (!line.averages.empty() && drawn(segment))
                {
                    const double average = line.averages[segment] + (line.averages[segment + 1] - line.averages[segment]) * (across - x(segment)) / step;
                    const double curve = plot.bottom - average * tall;
                    blend(pixel, color, FILL * std::clamp(below - curve + 0.5, 0.0, 1.0));
                }
                double distance = 1e9;
                for (int i = segment - reach; i <= segment + reach; i++)
                {
                    if (!drawn(i))
                        continue;
                    const double rise = y(i + 1) - y(i);
                    const double along = std::clamp(((across - x(i)) * step + (below - y(i)) * rise) / (step * step + rise * rise), 0.0, 1.0);
                    distance = (std::min)(distance, std::hypot(across - x(i) - along * step, below - y(i) - along * rise));
                }
                const double cover = std::clamp(half + 0.5 - distance, 0.0, 1.0);
                const double height = (plot.bottom - below) / tall;
                if (cover > 0)
                    blend(pixel, height >= chart.critical ? colors.critical : height >= chart.high ? colors.high : color, cover);
            }
        }
    }

    void paint(HWND window, const Chart& chart) const
    {
        PAINTSTRUCT job{};
        const HDC screen = BeginPaint(window, &job);
        RECT area{};
        GetClientRect(window, &area);
        const Canvas canvas(area.right, area.bottom);
        const auto fill = [&](const RECT& where, COLORREF color) {
            const HBRUSH brush = CreateSolidBrush(color);
            FillRect(canvas.dc, &where, brush);
            DeleteObject(brush);
        };
        fill(area, colors.background);
        const RECT plot{scaled(PADDING_X), scaled(PADDING_Y + 2 * ROW_HEIGHT + PLOT_TOP), area.right - scaled(PADDING_X), area.bottom - scaled(PADDING_X)};
        const int hairline = (std::max)(1, scaled(1));
        for (int i = 0; i <= 4; i++)
        {
            const int y = plot.top + (plot.bottom - plot.top) * i / 4;
            fill({plot.left, y, plot.right, y + hairline}, colors.border);
            const int x = plot.left + (plot.right - hairline - plot.left) * i / 4;
            fill({x, plot.top, x + hairline, plot.bottom}, colors.border);
        }
        GdiFlush();
        for (auto line = chart.lines.rbegin(); line != chart.lines.rend(); ++line) // The first line on top.
            drawLine(canvas, {plot.left, plot.top + (chart.title.empty() ? scaled(PEAK_HEIGHT) : 0), plot.right, plot.bottom}, chart, *line);

        SetBkMode(canvas.dc, TRANSPARENT);
        const HGDIOBJ previous = SelectObject(canvas.dc, font);
        TEXTMETRICW metrics{};
        GetTextMetricsW(canvas.dc, &metrics);
        int top = scaled(PADDING_Y) + (scaled(ROW_HEIGHT) - metrics.tmHeight) / 2;
        const auto write = [&](int x, UINT align, const std::wstring& text, COLORREF color) {
            SetTextColor(canvas.dc, color);
            SetTextAlign(canvas.dc, align | TA_TOP);
            ExtTextOutW(canvas.dc, x, top, 0, nullptr, text.c_str(), static_cast<UINT>(text.size()), nullptr);
        };
        // A short piece of the line in front of its name. Returns where the name begins.
        const auto key = [&](int x, const ChartLine& line) {
            const int middle = top + metrics.tmHeight / 2;
            fill({x, middle, x + scaled(KEY_WIDTH), middle + (std::max)(2, scaled(2))}, toneOf(line.tone));
            return x + scaled(KEY_WIDTH + KEY_GAP);
        };
        const auto peakRow = [&](int inset) {
            const bool normal = chart.peakLevel == Level::Normal;
            write(plot.left + inset, TA_LEFT, chart.peakLabel, normal ? colors.label : colors.of(chart.peakLevel));
            write(plot.right - inset, TA_RIGHT, chart.peak, normal ? colors.label : colors.of(chart.peakLevel));
        };
        if (chart.title.empty())
        {
            for (const ChartLine& line : chart.lines)
            {
                write(key(plot.left, line), TA_LEFT, line.name, colors.text);
                write(plot.right, TA_RIGHT, line.value, colors.text);
                top += scaled(ROW_HEIGHT);
            }
            top = plot.top + scaled(3);
            peakRow(scaled(5));
        }
        else
        {
            SelectObject(canvas.dc, titleFont);
            write(plot.left, TA_LEFT, chart.title, colors.of(chart.level));
            write(plot.right, TA_RIGHT, chart.value, colors.of(chart.level));
            SelectObject(canvas.dc, font);
            top += scaled(ROW_HEIGHT);
            if (chart.lines.size() == 1)
                peakRow(0);
            else
            {
                int x = plot.left;
                for (const ChartLine& line : chart.lines)
                {
                    const int width = scaled(KEY_WIDTH + KEY_GAP) + textWidth(canvas.dc, line.name);
                    if (x + width > plot.right)
                        break;
                    write(key(x, line), TA_LEFT, line.name, colors.label);
                    x += width + scaled(2 * KEY_GAP);
                }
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
        auto* self = reinterpret_cast<Charts*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        switch (message)
        {
        case WM_PAINT:
        {
            const size_t index = std::find(self->windows.begin(), self->windows.end(), window) - self->windows.begin();
            if (index >= self->charts.size())
                break;
            self->paint(window, self->charts[index]);
            return 0;
        }
        case WM_TIMER:
            self->advance();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEACTIVATE: // A click on a chart does not close the tooltip.
            return MA_NOACTIVATE;
        case WM_CLOSE: // Asked to close from outside: that means the program.
            PostMessageW(self->controller, WM_CLOSE, 0, 0);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HINSTANCE instance = nullptr;
    HWND controller = nullptr;
    std::vector<HWND> windows;
    std::vector<int> steps; // Of the wave, for each chart.
    bool open = false;
    bool animated = false;
    ULONGLONG waveStart = 0;
    std::vector<Chart> charts;
    Theme colors = Themes::DARK;
    HFONT font = nullptr;
    HFONT titleFont = nullptr;
    int dpi = 0;
};
