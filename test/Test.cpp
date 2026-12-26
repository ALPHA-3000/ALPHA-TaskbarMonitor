// Checks the number format, the drawing at several scalings and one live reading of every value.
// Writes the pictures widget.bmp and tooltip.bmp to look at.
#include "../src/Sampler.h"

#include "../src/About.h"
#include "../src/Drawing.h"
#include "../src/Format.h"
#include "../src/Tooltip.h"

#include <cstdio>

static int failures = 0;

static void check(bool good, const char* what)
{
    if (!good)
        failures++;
    printf("%s  %s\n", good ? "ok  " : "FAIL", what);
}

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

static void checkFormat()
{
    const double KB = 1024, MB = KB * 1024, GB = MB * 1024;
    check(Format::bytes(0) == L"0.00 KB" && Format::bytes(5.05 * KB) == L"5.05 KB" && Format::bytes(9.996 * KB) == L"10.0 KB", "small amounts");
    check(Format::bytes(99.96 * KB) == L"100 KB" && Format::bytes(999.4 * KB) == L"999 KB" && Format::bytes(999.6 * KB) == L"0.98 MB", "change of unit");
    check(Format::bytes(125.71 * MB) == L"126 MB" && Format::bytes(1.25 * GB, L"/s") == L"1.25 GB/s", "large amounts");
    check(Format::clock(16, 3) == L"16x 3.0GHz" && Format::clock(16, 0).empty() && Format::clock(0, 3) == L"3.0GHz", "clock");
    check(Format::share(610 * GB, 924 * GB) == L"610 / 924 GB" && Format::share(1260 * GB, 3725 * GB) == L"1.23 / 3.64 TB", "used and total in one unit");
    Readings now;
    check(Format::tooltip(now, {}).size() == 7, "no temperature row without a sensor");
    now.celsius = 88;
    const auto rows = Format::tooltip(now, {});
    check(rows.size() == 8 && rows[3].value == L"88\u00B0C" && rows[0].value == L"--", "temperature row, unknown value");
    now.drives = {{L'C', 610 * GB, 924 * GB}, {L'D', 95 * GB, 100 * GB}};
    const auto withDrives = Format::tooltip(now, {});
    check(withDrives.size() == 10 && withDrives[5].label == L"Disk C:" && withDrives[5].value == L"66%" && withDrives[6].level == Level::Critical, "one row per drive");
}

static void checkLevels()
{
    check(Format::percentLevel(80) == Level::Normal && Format::percentLevel(81) == Level::High && Format::percentLevel(90) == Level::High
        && Format::percentLevel(91) == Level::Critical && Format::percentLevel(NO_VALUE) == Level::Normal, "amber above 80%, red above 90%");
    check(Format::temperatureLevel(99) == Level::Normal && Format::temperatureLevel(100) == Level::Critical, "temperature red from 100 degrees, no amber");
    Format::Sustained peak;
    Level level = Level::Normal;
    for (int i = 0; i < 9; i++)
        level = peak.add(Level::Critical);
    check(level == Level::Normal && peak.add(Level::High) == Level::High && peak.add(Level::Normal) == Level::Normal, "a restless value counts after ten readings");
    const Options fahrenheit{true, true};
    check(Format::temperature(0, fahrenheit) == 32 && Format::temperature(91, fahrenheit) == 196 && Format::temperature(100, fahrenheit) == 212
        && Format::temperature(NO_VALUE, fahrenheit) == NO_VALUE && Format::temperature(91, {}) == 91, "Fahrenheit");
    Readings hot;
    hot.cpu = 95;
    hot.celsius = 101;
    const auto colored = Format::tooltip(hot, fahrenheit);
    const auto plain = Format::tooltip(hot, {false, false});
    check(colored[0].level == Level::Critical && colored[3].level == Level::Critical && colored[3].value == L"214\u00B0F", "tooltip with colors");
    check(plain[0].level == Level::Normal && plain[3].level == Level::Normal, "tooltip in a single color");
}

static void checkWidget()
{
    Readings usual;
    usual.cpu = 7;
    usual.memory = 67;
    usual.celsius = 93;
    Readings longest;
    longest.cpu = 95;
    longest.memory = 85;
    longest.celsius = 100;
    Readings full;
    full.cpu = full.memory = 100;
    full.celsius = 101;
    Readings noSensor = usual;
    noSensor.celsius = NO_VALUE;

    Canvas sheet(560, 280);
    std::fill(sheet.pixels, sheet.pixels + sheet.width * sheet.height, 0x292929);
    int top = 4;
    for (const int dpi : {96, 120, 144, 192})
    {
        const SIZE usualSize = WidgetDrawing::size(dpi, usual, {});
        int left = 4;
        bool fits = true;
        for (const Readings& now : {usual, longest, full, noSensor, Readings{}})
        {
            const Options options{now.celsius == 100, true};
            const SIZE size = WidgetDrawing::size(dpi, now, options);
            Canvas canvas(size.cx, size.cy);
            WidgetDrawing::draw(canvas, now, options, dpi, Themes::DARK);
            const int padding = MulDiv(WidgetDrawing::PADDING, dpi, 96);
            for (int y = 0; y < size.cy; y++)
                for (int x = 0; x < size.cx; x++)
                {
                    const DWORD pixel = canvas.pixels[y * size.cx + x];
                    const DWORD alpha = pixel >> 24;
                    const bool edge = y == 0 || y == size.cy - 1 || x < padding - 1 || x > size.cx - padding;
                    if (alpha == 0 || (edge && alpha > 1))
                        fits = false;
                    const DWORD under = 0x29 * (255 - alpha) / 255; // The taskbar shining through.
                    if (top + y < sheet.height && left + x < sheet.width)
                        sheet.pixels[(top + y) * sheet.width + left + x] = (pixel & 0xFFFFFF) + under * 0x010101;
                }
            left += size.cx + 8;
        }
        char what[64];
        sprintf_s(what, "widget at %d%%: %ld x %ld, text inside, no holes", dpi * 100 / 96, usualSize.cx, usualSize.cy);
        check(fits, what);
        top += usualSize.cy + 6;
    }
    save(sheet, "widget.bmp");
}

static void checkLine()
{
    Readings now;
    now.cpu = 43;
    now.memory = 61;
    now.celsius = 82;
    now.hidden = Level::High;
    const SIZE size = WidgetDrawing::size(96, now, {});
    const auto pixel = [&](const Options& options) {
        Canvas canvas(size.cx, size.cy);
        WidgetDrawing::draw(canvas, now, options, 96, Themes::DARK);
        return canvas.pixels[WidgetDrawing::LINE_TOP * size.cx + size.cx / 2];
    };
    check(pixel({}) == 0xFFFFB92E, "line for a hidden high value"); // Opaque amber.
    check(pixel({false, false}) >> 24 == 1, "no line without colors");

    Canvas sheet(2 * size.cx + 40, 48);
    std::fill(sheet.pixels, sheet.pixels + sheet.width * sheet.height, 0x292929);
    int left = 10;
    for (const Level shown : {Level::High, Level::Critical})
    {
        now.hidden = shown;
        Canvas canvas(size.cx, size.cy);
        WidgetDrawing::draw(canvas, now, {}, 96, Themes::DARK);
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        GdiAlphaBlend(sheet.dc, left, 3, size.cx, size.cy, canvas.dc, 0, 0, size.cx, size.cy, blend);
        left += size.cx + 20;
    }
    GdiFlush();
    save(sheet, "line.bmp");
}

static void checkFahrenheit()
{
    // 91, 93 and 100 degrees Celsius are 196, 199 and 212 Fahrenheit: colon, gap, three digits and the unit all fit.
    const Options options{true, true};
    Canvas sheet(300, 48);
    std::fill(sheet.pixels, sheet.pixels + sheet.width * sheet.height, 0x292929);
    int left = 10;
    bool free = true;
    for (const int celsius : {30, 91, 93, 100})
    {
        Readings now;
        now.cpu = celsius == 100 ? 100 : 23;
        now.memory = 64;
        now.celsius = celsius;
        const SIZE size = WidgetDrawing::size(96, now, options);
        Canvas canvas(size.cx, size.cy);
        SelectObject(canvas.dc, createFont(96));
        const int gap = WidgetDrawing::PADDING + textWidth(canvas.dc, L"M") + textWidth(canvas.dc, L":");
        WidgetDrawing::draw(canvas, now, options, 96, Themes::DARK);
        for (int y = 4; y < size.cy; y++)
            free = free && canvas.pixels[y * size.cx + gap] >> 24 < 64;
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        GdiAlphaBlend(sheet.dc, left, 3, size.cx, size.cy, canvas.dc, 0, 0, size.cx, size.cy, blend);
        left += size.cx + 6;
    }
    GdiFlush();
    check(free, "Fahrenheit: three digits stay clear of the colon");
    save(sheet, "fahrenheit.bmp");
}

static void checkTooltip()
{
    Readings now;
    now.cpu = 95;
    now.gpu = 4;
    now.memory = 85;
    now.celsius = 100;
    now.disk = 3;
    now.cores = 16;
    now.gigahertz = 4.2;
    now.memoryUsed = 77.8 * 1024 * 1024 * 1024;
    now.memoryTotal = 123.65 * 1024 * 1024 * 1024;
    now.today = 2.78 * 1024 * 1024 * 1024;
    now.up = 6.78 * 1024;
    now.down = 10.3 * 1024;
    Canvas sheet(400, 200);
    Tooltip tooltip;
    tooltip.create(GetModuleHandleW(nullptr), nullptr);
    int left = 0;
    for (const bool light : {false, true})
    {
        tooltip.show({900, 900, 960, 932}, 900, 96, light ? Themes::LIGHT : Themes::DARK, Format::tooltip(now, {}));
        UpdateWindow(tooltip.handle());
        DwmFlush();
        RECT area{};
        GetClientRect(tooltip.handle(), &area);
        const Canvas canvas(area.right, area.bottom);
        PrintWindow(tooltip.handle(), canvas.dc, 2 /* PW_RENDERFULLCONTENT */);
        BitBlt(sheet.dc, left, 0, area.right, area.bottom, canvas.dc, 0, 0, SRCCOPY);
        left += area.right + 10;
    }
    tooltip.hide();
    GdiFlush();
    check(left > 200, "tooltip drawn, dark and light");
    save(sheet, "tooltip.bmp");
}

// The picture for the README: docs\screenshot.png is this file, enlarged two times.
static void drawPicture()
{
    constexpr double GB = 1024.0 * 1024 * 1024;
    Readings now;
    now.cpu = 43;
    now.gpu = 12;
    now.memory = 85;
    now.celsius = 71;
    now.disk = 3;
    now.cores = 16;
    now.gigahertz = 4.2;
    now.memoryUsed = 27.1 * GB;
    now.memoryTotal = 31.8 * GB;
    now.today = 2.78 * GB;
    now.drives = {{L'C', 610 * GB, 924 * GB}, {L'D', 1260 * GB, 3725 * GB}};
    now.up = 6.78 * 1024;
    now.down = 10.3 * 1024;

    Tooltip tooltip;
    tooltip.create(GetModuleHandleW(nullptr), nullptr);
    tooltip.show({900, 900, 960, 932}, 900, 96, Themes::DARK, Format::tooltip(now, {}));
    UpdateWindow(tooltip.handle());
    DwmFlush();
    RECT area{};
    GetClientRect(tooltip.handle(), &area);
    const Canvas panel(area.right, area.bottom);
    PrintWindow(tooltip.handle(), panel.dc, 2 /* PW_RENDERFULLCONTENT */);
    tooltip.hide();
    GdiFlush();

    const SIZE size = WidgetDrawing::size(96, now, {});
    Canvas widget(size.cx, size.cy);
    WidgetDrawing::draw(widget, now, {}, 96, Themes::DARK);
    Canvas picture(360, panel.height + 76);
    const int barTop = picture.height - 48;
    for (int y = 0; y < picture.height; y++)
        for (int x = 0; x < picture.width; x++)
            picture.pixels[y * picture.width + x] = y < barTop ? 0x5B7C99 : 0x292929;
    BitBlt(picture.dc, (picture.width - panel.width) / 2, 12, panel.width, panel.height, panel.dc, 0, 0, SRCCOPY);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiAlphaBlend(picture.dc, (picture.width - widget.width) / 2, barTop + 3, widget.width, widget.height, widget.dc, 0, 0, widget.width, widget.height, blend);
    GdiFlush();
    save(picture, "picture.bmp");
}

static void checkAbout()
{
    Canvas sheet(820, 220);
    int left = 0;
    for (const Theme& theme : {Themes::DARK, Themes::LIGHT})
    {
        AboutWindow about;
        about.show(GetModuleHandleW(nullptr), theme, false);
        UpdateWindow(about.handle());
        DwmFlush();
        RECT area{};
        GetWindowRect(about.handle(), &area);
        const Canvas canvas(area.right - area.left, area.bottom - area.top);
        PrintWindow(about.handle(), canvas.dc, 2 /* PW_RENDERFULLCONTENT */);
        BitBlt(sheet.dc, left, 0, canvas.width, canvas.height, canvas.dc, 0, 0, SRCCOPY);
        left += canvas.width + 10;
        about.close();
        if (about.handle() != nullptr)
            left = 0;
    }
    GdiFlush();
    check(left > 600, "about window drawn, dark and light, and closed");
    save(sheet, "about.bmp");
}

static void checkLive()
{
    Sampler sampler;
    HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    sampler.start([&] { SetEvent(ready); });
    for (int i = 0; i < 4; i++)
        WaitForSingleObject(ready, 10000);
    const Readings now = sampler.latest();
    sampler.stop();
    for (const TooltipRow& row : Format::tooltip(now, {}))
        printf("      %ls %ls %ls\n", row.label.c_str(), row.detail.c_str(), row.value.c_str());
    check(now.cpu >= 0 && now.cpu <= 100, "live: CPU");
    check(now.memory > 0 && now.memory <= 100 && now.memoryUsed < now.memoryTotal, "live: memory");
    check(now.cores > 0 && now.gigahertz > 0.1 && now.gigahertz < 10, "live: cores and clock");
    check(now.disk >= 0 && now.disk <= 100, "live: disk");
    check(!now.drives.empty(), "live: at least one drive");
    check(now.up >= 0 && now.down >= 0 && now.today >= 0, "live: network");
}

int main()
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    checkFormat();
    checkLevels();
    checkWidget();
    checkLine();
    checkFahrenheit();
    checkTooltip();
    checkAbout();
    drawPicture();
    checkLive();
    printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
