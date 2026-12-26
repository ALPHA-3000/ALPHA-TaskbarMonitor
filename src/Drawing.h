// Draws the rows of the widget into a picture with transparency.
#pragma once

#include <windows.h>

#include <cmath>
#include <string>
#include <vector>

#include "Format.h"
#include "Theme.h"

// The system font of the Windows 11 taskbar, in the size of its clock.
constexpr wchar_t FONT_NAME[] = L"Segoe UI Variable Small";
constexpr int FONT_SIZE = 12;

inline HFONT createFont(int dpi, int weight = FW_NORMAL, int size = FONT_SIZE, const wchar_t* name = FONT_NAME)
{
    return CreateFontW(-MulDiv(size, dpi, 96), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, name);
}

inline int textWidth(HDC dc, const std::wstring& text)
{
    SIZE size{};
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    return size.cx;
}

// A picture in memory that GDI can draw into.
class Canvas
{
public:
    Canvas(int width, int height) : width(width), height(height), dc(CreateCompatibleDC(nullptr))
    {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
        previous = SelectObject(dc, bitmap);
    }

    ~Canvas()
    {
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    const int width;
    const int height;
    const HDC dc;
    DWORD* pixels = nullptr;

private:
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
};

namespace WidgetDrawing
{
// Sizes in pixels at 100% scaling.
constexpr int ROWS_HEIGHT = 32;
constexpr int LINE_TOP = 1; // The line above the rows, see draw().
constexpr int LINE_HEIGHT = 2;
constexpr int HEIGHT = 42;
constexpr int PADDING = 8;   // Left and right, part of the area that reacts to the mouse.
constexpr int WIDE_COLON_GAP = 2; // Between the colon and a three-digit number, see threeDigits().
constexpr int COLON_GAP = 4; // Between the colon and a two-digit number. The least that leaves room for "100%".
constexpr double CAP_HEIGHT = 0.7; // Height of a digit, as a share of the font size.

// Fahrenheit has three digits nearly all the time, so it gets the full space for them. Percent and Celsius only reach 100
// now and then: there the narrow "1" takes the space after the colon, and the widget stays small.
inline bool threeDigits(const Readings& now, const Options& options) { return options.fahrenheit && now.celsius != NO_VALUE; }

// The degree sign and its letter, one pixel closer than the font has them: then they are hardly wider than "%".
inline int degreeWidth(HDC dc, int dpi) { return textWidth(dc, L"\u00B0") - MulDiv(1, dpi, 96); }

inline int unitWidth(HDC dc, int dpi, const Options& options)
{
    return (std::max)(textWidth(dc, L"%"), degreeWidth(dc, dpi) + textWidth(dc, options.fahrenheit ? L"F" : L"C"));
}

inline int columnsWidth(HDC dc, int dpi, const Readings& now, const Options& options)
{
    const bool three = threeDigits(now, options);
    return textWidth(dc, L"M") + textWidth(dc, L":") + MulDiv(three ? WIDE_COLON_GAP : COLON_GAP, dpi, 96) + (three ? 3 : 2) * textWidth(dc, L"0")
        + unitWidth(dc, dpi, options);
}

inline SIZE size(int dpi, const Readings& now, const Options& options)
{
    const HDC dc = CreateCompatibleDC(nullptr);
    const HFONT font = createFont(dpi);
    const HGDIOBJ previous = SelectObject(dc, font);
    const SIZE result{columnsWidth(dc, dpi, now, options) + 2 * MulDiv(PADDING, dpi, 96), MulDiv(HEIGHT, dpi, 96)};
    SelectObject(dc, previous);
    DeleteObject(font);
    DeleteDC(dc);
    return result;
}
// The visible shape of a character, measured from the point it is drawn at.
struct Ink
{
    double left;
    double right;
    double middle() const { return (left + right) / 2; }
};

inline Ink inkOf(HDC dc, wchar_t character)
{
    GLYPHMETRICS metrics{};
    const MAT2 identity{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    if (GetGlyphOutlineW(dc, character, GGO_METRICS, &metrics, 0, nullptr, &identity) == GDI_ERROR)
        return {0, static_cast<double>(textWidth(dc, std::wstring(1, character)))};
    return {static_cast<double>(metrics.gmptGlyphOrigin.x), static_cast<double>(metrics.gmptGlyphOrigin.x) + metrics.gmBlackBoxX};
}
// Four columns: the letter centered below "M", the colon, the number aligned right, the unit aligned right.
// The picture is in the format of UpdateLayeredWindow: premultiplied, with the transparency in the top byte.
inline void draw(Canvas& canvas, const Readings& now, const Options& options, int dpi, const Theme& theme)
{
    const HDC dc = canvas.dc;
    std::fill(canvas.pixels, canvas.pixels + canvas.width * canvas.height, 0);
    const HFONT font = createFont(dpi);
    const HGDIOBJ previousFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));

    struct Row
    {
        wchar_t letter;
        int value;
        wchar_t unit;
        Level level;
    };
    std::vector<Row> rows{{L'C', now.cpu, L'%', Format::percentLevel(now.cpu)}, {L'M', now.memory, L'%', Format::percentLevel(now.memory)}};
    if (now.celsius != NO_VALUE)
        rows.push_back({L'T', Format::temperature(now.celsius, options), options.fahrenheit ? L'F' : L'C', Format::temperatureLevel(now.celsius)});

    // Whole pixels, so that the rows are equally far apart.
    const int left = MulDiv(PADDING, dpi, 96);
    const int unitLeft = left + columnsWidth(dc, dpi, now, options) - unitWidth(dc, dpi, options);
    // "%" ends where the letter of the temperature ends.
    const int percentShift = (std::max)(0,
        static_cast<int>(std::lround(degreeWidth(dc, dpi) + inkOf(dc, options.fahrenheit ? L'F' : L'C').right - inkOf(dc, L'%').right)));
    const int pitch = static_cast<int>(std::lround(MulDiv(ROWS_HEIGHT, dpi, 96) / 3.0));
    const int digits = static_cast<int>(std::lround(CAP_HEIGHT * MulDiv(FONT_SIZE, dpi, 96)));
    std::vector<COLORREF> colors(canvas.height, theme.text); // For every line of pixels.
    int baseline = (canvas.height - (static_cast<int>(rows.size()) - 1) * pitch - digits) / 2 + digits;
    for (const Row& row : rows)
    {
        const auto write = [&](int x, const std::wstring& text) { ExtTextOutW(dc, x, baseline, 0, nullptr, text.c_str(), static_cast<UINT>(text.size()), nullptr); };
        const auto centered = [&](int x, wchar_t widest, wchar_t character) {
            // Halves go down: rounding them up puts C and T one pixel too far right.
            write(x + static_cast<int>(std::ceil(inkOf(dc, widest).middle() - inkOf(dc, character).middle() - 0.5)), std::wstring(1, character));
        };
        SetTextAlign(dc, TA_LEFT | TA_BASELINE);
        centered(left, L'M', row.letter);
        write(left + textWidth(dc, L"M"), L":");
        const std::wstring number = row.value == NO_VALUE ? L"--" : std::to_wstring(row.value);
        const bool degrees = row.unit != L'%';
        const int digit = textWidth(dc, L"0");
        const bool squeezed = number.size() == 3 && !threeDigits(now, options);
        if (squeezed)
        {
            // Fits without a gap after the colon: a "1" is narrow, and the digits move one pixel closer together.
            const int kerning = MulDiv(1, dpi, 96);
            int x = unitLeft + (degrees ? 0 : percentShift);
            for (int i = 2; i >= 0; i--)
            {
                x -= digit;
                write(x, std::wstring(1, number[i]));
                x += kerning;
            }
        }
        if (row.value != NO_VALUE)
        {
            if (degrees)
                write(unitLeft, L"\u00B0");
            write(unitLeft + (degrees ? degreeWidth(dc, dpi) : percentShift), std::wstring(1, row.unit));
        }
        SetTextAlign(dc, TA_RIGHT | TA_BASELINE);
        if (!squeezed)
            write(unitLeft, number);
        if (options.colors)
            for (int y = (std::max)(0, baseline - digits - 1); y <= (std::min)(canvas.height - 1, baseline + 1); y++)
                colors[y] = theme.of(row.level);
        baseline += pitch;
    }
    SelectObject(dc, previousFont);
    DeleteObject(font);
    GdiFlush();

    // A line at the top says: something that only the tooltip shows is high. At the bottom, it would look like the mark
    // that Windows puts below open programs.
    if (options.colors && now.hidden != Level::Normal)
    {
        const int first = MulDiv(LINE_TOP, dpi, 96);
        const int last = first + (std::max)(1, MulDiv(LINE_HEIGHT, dpi, 96));
        for (int y = first; y < last; y++)
        {
            colors[y] = theme.of(now.hidden);
            std::fill(canvas.pixels + y * canvas.width + left, canvas.pixels + (y + 1) * canvas.width - left, 0xFFFFFF);
        }
    }

    // White text on black is the coverage of each pixel. At least 1 of 255, or the mouse would fall through the gaps.
    for (int i = 0; i < canvas.width * canvas.height; i++)
    {
        const DWORD coverage = canvas.pixels[i] & 0xFF;
        const COLORREF color = colors[i / canvas.width];
        const auto channel = [&](DWORD full) { return full * coverage / 255; };
        canvas.pixels[i] = ((std::max)(coverage, 1ul) << 24) | (channel(GetRValue(color)) << 16) | (channel(GetGValue(color)) << 8)
            | channel(GetBValue(color));
    }
}
} // namespace WidgetDrawing
