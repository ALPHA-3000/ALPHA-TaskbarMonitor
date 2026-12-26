// The colors, always the ones Windows uses for its own taskbar text. There is no option for them.
#pragma once

#include <windows.h>

#include "Format.h"
#include "Settings.h"

struct Theme
{
    COLORREF text;
    COLORREF label;      // Muted, for the labels and lines of the tooltip.
    COLORREF background; // Of the tooltip. The numbers in the taskbar have none.
    COLORREF border;
    COLORREF high;       // Amber.
    COLORREF critical;   // Red.
    COLORREF link;
    bool dark;

    COLORREF of(Level level) const { return level == Level::Critical ? critical : level == Level::High ? high : text; }
};

namespace Themes
{
constexpr Theme DARK{RGB(0xFF, 0xFF, 0xFF), RGB(0xC4, 0xC4, 0xC4), RGB(0x2C, 0x2C, 0x2C), RGB(0x4A, 0x4A, 0x4A),
    RGB(0xFF, 0xB9, 0x2E), RGB(0xFF, 0x6B, 0x5E), RGB(0x4C, 0xC2, 0xFF), true};
constexpr Theme LIGHT{RGB(0, 0, 0), RGB(0x5C, 0x5C, 0x5C), RGB(0xF9, 0xF9, 0xF9), RGB(0xD0, 0xD0, 0xD0),
    RGB(0x9D, 0x5D, 0x00), RGB(0xC4, 0x2B, 0x1C), RGB(0x00, 0x5F, 0xB8), false};

// The mode of the taskbar, which can differ from the mode of the apps.
inline Theme current()
{
    HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) && (contrast.dwFlags & HCF_HIGHCONTRASTON))
    {
        const COLORREF text = GetSysColor(COLOR_WINDOWTEXT);
        const COLORREF background = GetSysColor(COLOR_WINDOW);
        return {text, text, background, text, text, text, GetSysColor(COLOR_HOTLIGHT), GetRValue(background) + GetGValue(background) + GetBValue(background) < 3 * 128};
    }
    return Settings::lightTaskbar() ? LIGHT : DARK;
}

// Menus in the color of the taskbar. The two functions of Windows have no names, only numbers, so missing ones are no error.
inline void applyToMenus(bool dark)
{
    static const HMODULE library = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (library == nullptr)
        return;
    using SetPreferredAppMode = int(WINAPI*)(int);
    using FlushMenuThemes = void(WINAPI*)();
    const auto setMode = reinterpret_cast<SetPreferredAppMode>(GetProcAddress(library, MAKEINTRESOURCEA(135)));
    const auto flush = reinterpret_cast<FlushMenuThemes>(GetProcAddress(library, MAKEINTRESOURCEA(136)));
    if (setMode == nullptr || flush == nullptr)
        return;
    setMode(dark ? 2 /* ForceDark */ : 3 /* ForceLight */);
    flush();
}
} // namespace Themes
