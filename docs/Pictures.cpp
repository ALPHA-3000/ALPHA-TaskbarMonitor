// Draws the pictures of the README with the code of the program itself, at 200% scaling. Run docs\pictures.cmd.
#include "../src/Sampler.h"

#include "../src/About.h"
#include "../src/Drawing.h"
#include "../src/Format.h"
#include "../src/Tooltip.h"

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

// Places a window picture with round corners, a thin border and a soft shadow, as Windows shows it.
static void place(Canvas& picture, const Canvas& window, int left, int top, COLORREF border, double radius)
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
            pixel = mix(pixel, 0, 0.28 * std::clamp(1 - shadow / 30, 0.0, 1.0) * std::clamp(1 - shadow / 30, 0.0, 1.0));
            const double distance = outside(x + 0.5, y + 0.5);
            const double cover = std::clamp(0.5 - distance, 0.0, 1.0);
            if (cover <= 0)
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

int main()
{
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
    // Every picture for people who think in Celsius and for people who think in Fahrenheit.
    const auto both = [&](const Theme& theme, const std::string& name) {
        tooltipPicture(now, {false, true}, theme, name + "-celsius.bmp");
        tooltipPicture(now, {true, true}, theme, name + "-fahrenheit.bmp");
    };
    both(Themes::DARK, "dark");
    both(Themes::LIGHT, "light");

    now.cpu = 87;
    now.drives = {{L'C', 868 * GB, 924 * GB}, {L'D', 1260 * GB, 3725 * GB}};
    now.hidden = Level::Critical;
    both(Themes::DARK, "warning");
    return 0;
}
