// Draws the pictures of the README with the code of the program itself, at 200% scaling. Run docs\pictures.cmd.
#include "../src/Sampler.h"

#include "../src/About.h"
#include "../src/Drawing.h"
#include "../src/Format.h"
#include "../src/History.h"
#include "../src/Tooltip.h"

#include <shlobj.h>
#include <shobjidl.h>

#include <cmath>
#include <cstdio>
#include <string>

static constexpr int DPI = 192;
static constexpr int WIDTH = 760;
static constexpr int BAR = 96;    // Height of the taskbar.
static constexpr int MARGIN = 40; // Above the tooltip.

static void save(const Canvas& canvas, const char* path)
{
    BITMAPINFOHEADER header{sizeof(BITMAPINFOHEADER), canvas.width, -canvas.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    const DWORD size = static_cast<DWORD>(canvas.width * canvas.height * 4);
    BITMAPFILEHEADER file{0x4D42, 54 + size, 0, 0, 54};
    FILE* out = nullptr;
    if (fopen_s(&out, path, "wb") != 0)
        return;
    fwrite(&file, sizeof(file), 1, out);
    fwrite(&header, sizeof(header), 1, out);
    fwrite(canvas.pixels, size, 1, out);
    fclose(out);
}

static DWORD mix(DWORD under, DWORD over, double share)
{
    DWORD result = 0;
    for (int shift = 0; shift < 24; shift += 8)
        result |= static_cast<DWORD>(std::lround((under >> shift & 255) * (1 - share) + (over >> shift & 255) * share)) << shift;
    return result;
}

// A calm background, like a wallpaper.
static void background(Canvas& picture, bool dark)
{
    const DWORD first = dark ? 0x1B3A5C : 0xBFD9EE;
    const DWORD last = dark ? 0x3F7C8C : 0xE8F1F2;
    for (int y = 0; y < picture.height; y++)
        for (int x = 0; x < picture.width; x++)
            picture.pixels[y * picture.width + x] = mix(first, last, (static_cast<double>(x) / picture.width + static_cast<double>(y) / picture.height) / 2);
}

// Places a window picture with round corners, a thin border and a soft shadow, as Windows shows it. Windows next to each
// other get their shadows first, or each shadow would fall on the window before.
static void place(Canvas& picture, const Canvas& window, int left, int top, COLORREF border, double radius, double darkness = 0.28, bool onlyShadow = false)
{
    const auto outside = [&](double x, double y) { // Distance from the rounded edge, negative inside.
        const double dx = (std::max)({radius - x, x - (window.width - radius), 0.0});
        const double dy = (std::max)({radius - y, y - (window.height - radius), 0.0});
        const double straight = (std::max)({-x, x - window.width, -y, y - window.height});
        return dx > 0 && dy > 0 ? std::sqrt(dx * dx + dy * dy) - radius : straight;
    };
    const DWORD line = GetRValue(border) << 16 | GetGValue(border) << 8 | GetBValue(border);
    for (int y = -40; y < window.height + 40; y++)
        for (int x = -40; x < window.width + 40; x++)
        {
            if (left + x < 0 || left + x >= picture.width || top + y < 0 || top + y >= picture.height)
                continue;
            DWORD& pixel = picture.pixels[(top + y) * picture.width + left + x];
            const double shadow = outside(x + 0.5, y - 9.5);
            pixel = mix(pixel, 0, darkness * std::clamp(1 - shadow / 30, 0.0, 1.0) * std::clamp(1 - shadow / 30, 0.0, 1.0));
            const double distance = outside(x + 0.5, y + 0.5);
            const double cover = std::clamp(0.5 - distance, 0.0, 1.0);
            if (cover <= 0 || onlyShadow)
                continue;
            const bool inside = x >= 0 && y >= 0 && x < window.width && y < window.height;
            const DWORD content = inside ? window.pixels[y * window.width + x] & 0xFFFFFF : line;
            pixel = mix(pixel, distance > -2 ? line : content, cover);
        }
}

static void tooltipPicture(const Readings& now, const Options& options, const Theme& theme, const std::string& path)
{
    Tooltip tooltip;
    tooltip.create(GetModuleHandleW(nullptr), nullptr);
    tooltip.show({900, 900, 1020, 984}, 900, DPI, theme, Format::tooltip(now, options));
    UpdateWindow(tooltip.handle());
    DwmFlush();
    RECT area{};
    GetClientRect(tooltip.handle(), &area);
    const Canvas panel(area.right, area.bottom);
    PrintWindow(tooltip.handle(), panel.dc, 2 /* PW_RENDERFULLCONTENT */);
    tooltip.hide();
    GdiFlush();

    Canvas picture(WIDTH, MARGIN + panel.height + 16 + BAR);
    background(picture, theme.dark);
    const int barTop = picture.height - BAR;
    const DWORD bar = theme.dark ? 0x232323 : 0xEFF3F8;
    for (int i = barTop * picture.width; i < picture.width * picture.height; i++)
        picture.pixels[i] = bar;
    place(picture, panel, (WIDTH - panel.width) / 2, MARGIN, theme.border, 8);

    const SIZE size = WidgetDrawing::size(DPI, now, options);
    Canvas widget(size.cx, size.cy);
    WidgetDrawing::draw(widget, now, options, DPI, theme);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiAlphaBlend(picture.dc, (WIDTH - size.cx) / 2, barTop + (BAR - size.cy) / 2, size.cx, size.cy, widget.dc, 0, 0, size.cx, size.cy, blend);
    GdiFlush();
    save(picture, path.c_str());
}

// Ten minutes of a PC at work, with a few bursts.
static Readings tenMinutes(History& history, Readings now)
{
    const auto wave = [](double second, double length) { return std::sin(second * 6.2832 / length); };
    const auto burst = [](double second, double from, double to) { return std::clamp((std::min)(second - from, to - second) / 6, 0.0, 1.0); };
    for (int second = 0; second <= 600; second++)
    {
        const double restless = (second * 7919 % 101) / 100.0; // The same in every run.
        const double work = burst(second, 330, 372);
        now.cpu = static_cast<int>(27 + 7 * wave(second, 170) + 4 * wave(second, 47) + 13 * restless + 50 * work);
        now.gpu = static_cast<int>(5 + 5 * restless + 58 * burst(second, 120, 205));
        now.memory = static_cast<int>(55 + 3 * wave(second, 900) + 9 * burst(second, 300, 480));
        now.celsius = static_cast<int>(62 + 3 * wave(second, 170) + 2 * restless + 17 * burst(second, 335, 400));
        now.disk = static_cast<int>(2 + 5 * restless + (second % 97 < 5 ? 38 : 0) + 72 * burst(second, 318, 345));
        now.disks = {{L"C:", now.disk}};
        now.up = (30 + 90 * restless + 900 * burst(second, 430, 500)) * 1024;
        now.down = (80 + 330 * restless + 5200 * burst(second, 210, 300) + 1900 * burst(second, 520, 560)) * 1024;
        history.add(now, second);
    }
    now.memoryUsed = now.memoryTotal * now.memory / 100;
    return now;
}

// A taskbar as it looks on a new PC: the weather, Start, some programs of Windows and the clock.
static void drawTaskbar(Canvas& picture, int top, int scale, const Theme& theme)
{
    const auto px = [&](double pixels) { return static_cast<int>(std::lround(pixels * scale / 96)); };
    const int height = picture.height - top;
    const int middle = top + height / 2;
    for (int y = top; y < picture.height; y++)
        std::fill(picture.pixels + y * picture.width, picture.pixels + (y + 1) * picture.width, y < top + px(1) ? (theme.dark ? 0x3A3A3A : 0xD5DAE0) : theme.dark ? 0x232323 : 0xEFF3F8);

    // The sun of the weather.
    const double radius = px(9);
    const double sun = px(31);
    for (int y = middle - px(10); y <= middle + px(10); y++)
        for (int x = px(21); x <= px(41); x++)
            picture.pixels[y * picture.width + x] = mix(picture.pixels[y * picture.width + x], mix(0xFFB52E, 0xF26B1D, std::clamp((y - middle + radius) / (2 * radius), 0.0, 1.0)),
                std::clamp(radius + 0.5 - std::hypot(x + 0.5 - sun, y + 0.5 - middle), 0.0, 1.0));

    // Start: four panes.
    constexpr const wchar_t* PROGRAMS[] = {L"Microsoft.Windows.Explorer", L"MSEdge", L"Microsoft.WindowsStore_8wekyb3d8bbwe!App", L"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App",
        L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App", L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel"};
    const int pitch = px(44);
    int center = picture.width / 2 - pitch * 7 / 2;
    const int pane = px(10.5);
    const int seam = px(1);
    for (int y = 0; y < 2 * pane + seam; y++)
        for (int x = 0; x < 2 * pane + seam; x++)
            if ((x < pane || x >= pane + seam) && (y < pane || y >= pane + seam))
                picture.pixels[(middle - pane + y) * picture.width + center - pane + x] = mix(0x7FE3FF, 0x0A84E0, (x + y) / (4.0 * pane));
    GdiFlush();

    SetBkMode(picture.dc, TRANSPARENT);
    SetTextColor(picture.dc, theme.text);
    const HFONT font = createFont(scale);
    const HFONT glyphs = createFont(scale, FW_NORMAL, 16, L"Segoe Fluent Icons");
    const HGDIOBJ previous = SelectObject(picture.dc, font);
    const auto write = [&](HFONT with, UINT align, int x, int baseline, const std::wstring& text) {
        SelectObject(picture.dc, with);
        SetTextAlign(picture.dc, align | TA_BASELINE);
        ExtTextOutW(picture.dc, x, baseline, 0, nullptr, text.c_str(), static_cast<UINT>(text.size()), nullptr);
    };
    const int upper = middle - px(3.5);
    const int lower = middle + px(12.5);
    write(font, TA_LEFT, px(50), upper, L"9\u00B0C");
    write(font, TA_LEFT, px(50), lower, L"Sunny");
    const auto glyph = [&](int x, wchar_t character) { write(glyphs, TA_CENTER, x, middle + px(8), std::wstring(1, character)); };
    glyph(center += pitch, L'\uE721'); // Search.
    for (const wchar_t* program : PROGRAMS)
    {
        center += pitch;
        IShellItemImageFactory* factory = nullptr;
        if (FAILED(SHCreateItemInKnownFolder(FOLDERID_AppsFolder, KF_FLAG_DONT_VERIFY, program, IID_PPV_ARGS(&factory))))
            continue;
        const int size = px(24);
        HBITMAP icon = nullptr;
        if (SUCCEEDED(factory->GetImage({size, size}, SIIGBF_ICONONLY, &icon)))
        {
            const HDC source = CreateCompatibleDC(nullptr);
            const HGDIOBJ before = SelectObject(source, icon);
            const Canvas copy(size, size);
            BitBlt(copy.dc, 0, 0, size, size, source, 0, 0, SRCCOPY);
            GdiFlush();
            for (int i = 0; i < size * size; i++) // The colors are not premultiplied, as GdiAlphaBlend needs them.
            {
                DWORD& pixel = picture.pixels[(middle - size / 2 + i / size) * picture.width + center - size / 2 + i % size];
                pixel = mix(pixel, copy.pixels[i] & 0xFFFFFF, (copy.pixels[i] >> 24) / 255.0);
            }
            SelectObject(source, before);
            DeleteDC(source);
            DeleteObject(icon);
        }
        factory->Release();
    }
    const int right = picture.width;
    glyph(right - px(188), L'\uE70E');  // Hidden icons.
    glyph(right - px(160), L'\uE701');  // Network.
    glyph(right - px(136), L'\uE767');  // Volume.
    write(font, TA_RIGHT, right - px(46), upper, L"10:24 AM");
    write(font, TA_RIGHT, right - px(46), lower, L"12/27/2026");
    glyph(right - px(24), L'\uEA8F'); // Notifications.
    SelectObject(picture.dc, previous);
    DeleteObject(font);
    DeleteObject(glyphs);
    GdiFlush();
}

// The whole width of the screen, at 150% scaling so that the text is still readable in the README.
static void chartsPicture(const Readings& now, const std::vector<Chart>& charts, const Options& options, const Theme& theme, const std::string& path)
{
    constexpr int SCALE = 144;
    constexpr int TASKBAR = 72;
    constexpr int TOP = 1000;
    const int width = GetSystemMetrics(SM_CXSCREEN);
    const SIZE size = WidgetDrawing::size(SCALE, now, options);
    const int left = MulDiv(162, SCALE, 96);
    Tooltip tooltip;
    tooltip.create(GetModuleHandleW(nullptr), nullptr);
    tooltip.show({left, TOP, left + size.cx, TOP + TASKBAR}, TOP, SCALE, theme, Format::tooltip(now, options), charts, true);
    std::vector<HWND> windows = tooltip.chartHandles();
    windows.push_back(tooltip.handle());
    for (const HWND window : windows)
        UpdateWindow(window);
    DwmFlush();
    DwmFlush();
    RECT first{};
    GetWindowRect(tooltip.handle(), &first);

    Canvas picture(width, 60 + TOP - first.top + TASKBAR);
    background(picture, theme.dark);
    const int barTop = picture.height - TASKBAR;
    drawTaskbar(picture, barTop, SCALE, theme);
    for (const bool onlyShadow : {true, false})
        for (const HWND window : windows)
        {
            RECT area{};
            GetWindowRect(window, &area);
            const Canvas panel(area.right - area.left, area.bottom - area.top);
            PrintWindow(window, panel.dc, 2 /* PW_RENDERFULLCONTENT */);
            GdiFlush();
            place(picture, panel, area.left, barTop - TOP + area.top, theme.border, 6, onlyShadow ? (theme.dark ? 0.2 : 0.08) : 0, onlyShadow);
        }
    tooltip.hide();
    Canvas widget(size.cx, size.cy);
    WidgetDrawing::draw(widget, now, options, SCALE, theme);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiAlphaBlend(picture.dc, left, barTop + (TASKBAR - size.cy) / 2, size.cx, size.cy, widget.dc, 0, 0, size.cx, size.cy, blend);
    GdiFlush();
    save(picture, path.c_str());
}

int main()
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    constexpr double GB = 1024.0 * 1024 * 1024;
    Readings now;
    now.cpu = 43;
    now.gpu = 12;
    now.memory = 58;
    now.celsius = 71;
    now.disk = 3;
    now.cores = 16;
    now.gigahertz = 4.2;
    now.memoryUsed = 18.4 * GB;
    now.memoryTotal = 31.8 * GB;
    now.drives = {{L'C', 610 * GB, 924 * GB}, {L'D', 1260 * GB, 3725 * GB}};
    now.upToday = 0.36 * GB;
    now.downToday = 2.42 * GB;
    now.up = 6.78 * 1024;
    now.down = 412.0 * 1024;
    now.top = {L"Microsoft Teams", 9, L"Microsoft Edge", 2.41 * GB};
    // Every picture for people who think in Celsius and for people who think in Fahrenheit.
    const auto both = [&](const Theme& theme, const std::string& name) {
        tooltipPicture(now, {false, true}, theme, name + "-celsius.bmp");
        tooltipPicture(now, {true, true}, theme, name + "-fahrenheit.bmp");
    };
    both(Themes::DARK, "dark");
    both(Themes::LIGHT, "light");

    History history;
    const Readings busy = tenMinutes(history, now);
    const Options wide{false, true, 600, true};
    chartsPicture(busy, history.charts(busy, wide), wide, Themes::DARK, "charts-dark.bmp");
    chartsPicture(busy, history.charts(busy, wide), wide, Themes::LIGHT, "charts-light.bmp");

    now.cpu = 87;
    now.drives = {{L'C', 868 * GB, 924 * GB}, {L'D', 1260 * GB, 3725 * GB}};
    now.hidden = Level::Critical;
    both(Themes::DARK, "warning");
    return 0;
}
