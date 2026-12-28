// Checks the number format, the drawing at several scalings and one live reading of every value.
// Writes the pictures widget.bmp and tooltip.bmp to look at.
#include "../src/Sampler.h"

#include "../src/About.h"
#include "../src/Drawing.h"
#include "../src/Format.h"
#include "../src/History.h"
#include "../src/Tooltip.h"
#include "../src/Widget.h"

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
    check(Format::tooltip(now, {}).size() == 9, "no temperature row without a sensor");
    now.celsius = 88;
    const auto rows = Format::tooltip(now, {});
    check(rows.size() == 10 && rows[3].value == L"88\u00B0C" && rows[0].value == L"--", "temperature row, unknown value");
    now.up = 25.8 * KB;
    now.upToday = 1.25 * GB;
    now.downToday = 3.5 * GB;
    const auto traffic = Format::tooltip(now, {});
    check(traffic[5].value == L"4.75 GB" && traffic[6].detail == L"1.25 GB" && traffic[6].value == L"25.8 KB/s" && traffic[7].detail == L"3.50 GB", "traffic of the day, in total and next to each speed");
    now.drives = {{L'C', 610 * GB, 924 * GB}, {L'D', 95 * GB, 100 * GB}};
    const auto withDrives = Format::tooltip(now, {});
    check(withDrives.size() == 12 && withDrives[5].label == L"Disk C:" && withDrives[5].value == L"66%" && withDrives[6].level == Level::Critical, "one row per drive");
    check(withDrives[10].value == L"--" && withDrives[11].value == L"--" && withDrives[11].detail.empty(), "top apps: nothing before the first reading");
    now.top = {L"Microsoft Teams", 9, L"Microsoft Edge", 2.4 * GB};
    const auto withApps = Format::tooltip(now, {});
    check(withApps[10].label == L"Top CPU:" && withApps[10].detail == L"Microsoft Teams" && withApps[10].value == L"9%" && withApps[11].detail == L"Microsoft Edge"
        && withApps[11].value == L"2.40 GB", "top apps: name and value");
    check(Format::tooltip(now, {false, true, 60, false, false}).size() == 10, "top apps: switched off");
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

// Both sides of a normal taskbar and of the mirrored one of Arabic and Hebrew Windows.
static void checkPlace()
{
    const SIZE size = WidgetDrawing::size(96, {}, {});
    const RECT bar{300, 300, 1100, 348};
    const RECT trayRight{900, 300, 1100, 348};
    const RECT trayLeft{300, 300, 500, 348};
    const auto x = [&](bool left, bool mirrored) { return Widget::place(bar, mirrored ? trayLeft : trayRight, size, 162, left, mirrored).left; };
    check(x(true, false) == 462 && x(false, false) == 900 - size.cx, "place: behind the weather, or next to the clock");
    check(x(false, true) == 1100 - 162 - size.cx && x(true, true) == 500, "place: the same in a mirrored taskbar");

    WNDCLASSW type{};
    type.lpfnWndProc = DefWindowProcW;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hbrBackground = CreateSolidBrush(RGB(35, 35, 35));
    type.lpszClassName = L"TestTaskbar";
    RegisterClassW(&type);
    Readings now;
    now.cpu = 43;
    now.memory = 61;
    now.celsius = 82;
    bool good = true;
    std::vector<DWORD> pictures[2];
    for (const bool mirrored : {false, true})
    {
        const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | (mirrored ? WS_EX_LAYOUTRTL : 0), type.lpszClassName, L"", WS_POPUP, bar.left, bar.top, bar.right - bar.left,
            bar.bottom - bar.top, nullptr, nullptr, type.hInstance, nullptr);
        const HWND child = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE, type.lpszClassName, L"", WS_CHILD, 0, 0, 0, 0, window, nullptr, type.hInstance, nullptr);
        ShowWindow(window, SW_SHOWNOACTIVATE);
        good = good && Widget::mirrored(window) == mirrored && Widget::mirrored(child) == mirrored; // The child inherits it.
        for (const bool left : {true, false})
        {
            const RECT wanted = Widget::place(bar, mirrored ? trayLeft : trayRight, size, 162, left, mirrored);
            const RECT area = Widget::inside(window, wanted);
            SetWindowPos(child, HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            RECT place{};
            GetWindowRect(child, &place);
            good = good && EqualRect(&place, &wanted);
        }
        SIZE full = size;
        Canvas canvas(size.cx, size.cy);
        WidgetDrawing::draw(canvas, now, {}, 96, Themes::DARK);
        POINT origin{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        good = good && UpdateLayeredWindow(child, nullptr, nullptr, &full, canvas.dc, &origin, 0, &blend, ULW_ALPHA);
        UpdateWindow(window);
        DwmFlush();
        DwmFlush();
        RECT place{};
        GetWindowRect(child, &place);
        const Canvas seen(size.cx, size.cy);
        const HDC screen = GetDC(nullptr);
        BitBlt(seen.dc, 0, 0, size.cx, size.cy, screen, place.left, place.top, SRCCOPY);
        ReleaseDC(nullptr, screen);
        GdiFlush();
        pictures[mirrored].assign(seen.pixels, seen.pixels + size.cx * size.cy);
        DestroyWindow(window);
    }
    check(good, "place: a window in a normal and in a mirrored taskbar stands there");
    const bool visible = std::any_of(pictures[0].begin(), pictures[0].end(), [](DWORD pixel) { return (pixel & 0xFF) > 200; });
    check(visible && pictures[0] == pictures[1], "place: the text itself is not mirrored");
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

// Every speed, from nothing to 10 gigabits and more, stays clear of the amount on its left.
static void checkSpeedRoom()
{
    bool fits = true;
    for (const int dpi : {96, 120, 144, 192})
    {
        const Canvas canvas(1, 1);
        const HFONT font = createFont(dpi);
        const HGDIOBJ previous = SelectObject(canvas.dc, font);
        const int room = textWidth(canvas.dc, SPEED_ROOM) - textWidth(canvas.dc, L" ");
        for (double speed = 1; speed < 9e9; speed *= 1.003)
            fits = fits && textWidth(canvas.dc, Format::bytes(speed, L"/s")) <= room;
        const int tile = MulDiv(Charts::LEAST_WIDTH - 2 * Charts::PADDING_X - Charts::KEY_WIDTH - Charts::KEY_GAP, dpi, 96);
        fits = fits && textWidth(canvas.dc, L"Download") + room <= tile; // The room has a space in front.
        SelectObject(canvas.dc, previous);
        DeleteObject(font);
    }
    check(fits, "room for every speed, in the tooltip and in the smallest chart");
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
    now.upToday = 412.0 * 1024 * 1024;
    now.downToday = 2.38 * 1024 * 1024 * 1024;
    now.up = 6.78 * 1024;
    now.down = 10.3 * 1024;
    now.top = {L"Visual Studio Code", 12, L"Host Process With a Very Long Name", 7.6 * 1024 * 1024 * 1024};
    Canvas sheet(1240, 260);
    Tooltip tooltip;
    tooltip.create(GetModuleHandleW(nullptr), nullptr);
    int left = 0;
    int widths[4]{};
    int shown = 0;
    for (const auto& [light, apps] : {std::pair{false, true}, std::pair{true, true}, std::pair{false, false}, std::pair{true, false}})
    {
        tooltip.show({900, 900, 960, 932}, 900, 96, light ? Themes::LIGHT : Themes::DARK, Format::tooltip(now, {false, true, 60, false, apps}));
        UpdateWindow(tooltip.handle());
        DwmFlush();
        RECT area{};
        GetClientRect(tooltip.handle(), &area);
        const Canvas canvas(area.right, area.bottom);
        PrintWindow(tooltip.handle(), canvas.dc, 2 /* PW_RENDERFULLCONTENT */);
        BitBlt(sheet.dc, left, 0, area.right, area.bottom, canvas.dc, 0, 0, SRCCOPY);
        left += area.right + 10;
        widths[shown++] = area.right;
    }
    now.top = {L"System", 100, L"Any", 99.9 * 1024 * 1024 * 1024};
    tooltip.show({900, 900, 960, 932}, 900, 96, Themes::DARK, Format::tooltip(now, {}));
    RECT other{};
    GetClientRect(tooltip.handle(), &other);
    printf("      %d pixels wide, %d without the apps\n", widths[0], widths[2]);
    check(other.right == widths[0], "tooltip as wide with a short name as with a long one");
    tooltip.hide();
    GdiFlush();
    check(left > 200, "tooltip drawn, dark and light");
    save(sheet, "tooltip.bmp");
}

// A minute with a short peak of the processor, a temperature that touches 100 degrees and a download.
static Readings busyMinute(History& history)
{
    Readings now;
    now.cores = 16;
    now.gigahertz = 4.2;
    now.memoryUsed = 101.0 * 1024 * 1024 * 1024;
    now.memoryTotal = 123.65 * 1024 * 1024 * 1024;
    now.drives = {{L'C', 709.0 * 1024 * 1024 * 1024, 924.0 * 1024 * 1024 * 1024}};
    now.upToday = 412.0 * 1024 * 1024;
    now.downToday = 2.38 * 1024 * 1024 * 1024;
    for (int second = 0; second < 70; second++)
    {
        const bool peak = second > 38 && second < 43;
        now.cpu = peak ? 97 : 34 + 7 * (second * second % 5) - second % 3;
        now.gpu = 4 + second % 4 * 2 + (second > 50 && second < 56 ? 60 : 0);
        now.memory = 78 + (second > 40 ? 3 : 0);
        now.celsius = peak ? 101 : 84 + second % 6;
        now.disks = {{L"C:", second % 9 == 0 ? 88 : 3 + second % 7}};
        now.disk = now.disks[0].busy;
        now.up = (20 + second % 11 * 6) * 1024.0;
        now.down = second > 20 && second < 33 ? 11.6e6 - second % 5 * 9e5 : 330 * 1024.0;
        history.add(now, 1000 + second);
    }
    return now;
}

// From a small tablet to a large screen, with the widget on both sides.
static void checkLayout()
{
    struct Screen
    {
        int width;
        int dpi;
    };
    bool good = true;
    int twoRows = 0;
    for (const Screen& shown : {Screen{1280, 144}, Screen{1366, 96}, Screen{1366, 120}, Screen{1920, 96}, Screen{1920, 120}, Screen{1920, 144}, Screen{1920, 192}, Screen{2560, 96},
             Screen{2560, 144}, Screen{3840, 144}, Screen{3840, 192}, Screen{3840, 288}})
        for (const bool left : {true, false})
            for (const bool stretched : {false, true})
                for (const auto& [count, tooltipWidth] : {std::pair{5, 216}, std::pair{6, 216}, std::pair{5, 286}, std::pair{6, 286}}) // Without and with the top apps.
                {
                    const auto scaled = [&](int pixels) { return MulDiv(pixels, shown.dpi, 96); };
                    const int gap = scaled(Charts::GAP);
                    const RECT screen{-shown.width, 0, 0, 1080}; // Not the first monitor.
                    const int width = scaled(tooltipWidth);
                    const int middle = left ? screen.left + scaled(210) : screen.right - scaled(258); // Of the widget.
                    const auto [tooltip, room] = Tooltip::place({middle - scaled(30), 1000 + gap, middle + scaled(30), 1000 + gap + scaled(48)}, 1000 + gap, screen, shown.dpi, {width, scaled(tooltipWidth - 20)}, count, stretched);
                    good = good && room == count;
                    const std::vector<RECT> tiles = Charts::layout(tooltip, screen, shown.dpi, count, stretched);
                    good = good && static_cast<int>(tiles.size()) == count;
                    std::vector<RECT> all = tiles;
                    all.push_back(tooltip);
                    int nearest = shown.width;
                    for (size_t i = 0; i < all.size(); i++)
                    {
                        const RECT& one = all[i];
                        nearest = (std::min)({nearest, static_cast<int>(one.left - screen.left), static_cast<int>(screen.right - one.right)});
                        good = good && one.left >= screen.left + gap && one.right <= screen.right - gap && one.top >= tooltip.top && one.bottom <= tooltip.bottom
                            && one.right - one.left >= scaled(Charts::LEAST_WIDTH);
                        for (size_t j = i + 1; j < all.size(); j++) // At least the gap between any two.
                            good = good && (one.right + gap <= all[j].left || all[j].right + gap <= one.left || one.bottom + gap <= all[j].top || all[j].bottom + gap <= one.top);
                    }
                    const RECT& outer = left ? *std::max_element(tiles.begin(), tiles.end(), [](const RECT& a, const RECT& b) { return a.right < b.right; }) : tiles[0];
                    if (stretched)
                        good = good && (left ? outer.right == screen.right - gap : outer.left == screen.left + gap);
                    twoRows += tiles.back().top != tiles[0].top;
                }
    check(good, "layout: tiles on screens of all sizes, inside, readable and with equal gaps");
    check(twoRows > 0 && twoRows < 96, "layout: one row, or two on small screens");

    const auto room = [](int width, bool stretched) {
        const RECT screen{0, 0, width, 600};
        const auto [tooltip, charts] = Tooltip::place({162, 552, 222, 600}, 552, screen, 96, {286, 270}, 6, stretched);
        bool inside = tooltip.left >= Charts::GAP && (width < 302 || tooltip.right <= width - Charts::GAP);
        for (const RECT& tile : Charts::layout(tooltip, screen, 96, charts, stretched))
            inside = inside && tile.left >= tooltip.right + Charts::GAP && tile.right <= width - Charts::GAP && tile.right - tile.left >= Charts::LEAST_WIDTH;
        return inside ? charts : -1;
    };
    bool always = true;
    int before = 0;
    for (int width = 320; width <= 1920; width++)
        for (const bool stretched : {false, true})
        {
            const int charts = room(width, stretched);
            always = always && charts >= before; // More room never means fewer charts.
            before = charts;
        }
    check(always && room(400, false) == 0 && room(500, false) == 2 && room(700, true) == 4 && room(800, false) == 6, "layout: fewer charts on a very small screen, or none");
}

// The time that this thread has worked. Other programs on a busy PC do not count.
static ULONGLONG workMs()
{
    FILETIME ignored, kernel, user;
    GetThreadTimes(GetCurrentThread(), &ignored, &ignored, &kernel, &user);
    return ((static_cast<ULONGLONG>(kernel.dwHighDateTime) << 32) + kernel.dwLowDateTime + (static_cast<ULONGLONG>(user.dwHighDateTime) << 32) + user.dwLowDateTime) / 10000;
}

static void checkCharts()
{
    History history;
    const Readings now = busyMinute(history);
    const auto charts = history.charts(now, {false, true, 60});
    check(charts.size() == 6 && charts[0].lines[0].heights.size() == 61 && charts[0].peakLabel == L"1m Peak", "charts: the last minute of every value");
    check(charts[0].peak == L"97%" && charts[0].peakLevel == Level::Critical && charts[0].level == Level::Normal, "charts: a peak that is over");
    check(charts[3].peak == L"101\u00B0C" && history.charts(now, {true, true})[3].peak == L"214\u00B0F", "charts: Celsius and Fahrenheit");
    check(history.charts(now, {true, false})[0].critical > 1 && charts[5].lines.size() == 2 && history.charts(now, {false, true, 0}).empty(), "charts: a single color, no charts, upload and download together");
    check(history.charts(now, {})[0].peakLabel == L"10m Peak", "charts: ten minutes by default");
    Readings noSensor = now;
    noSensor.celsius = NO_VALUE;
    check(history.charts(noSensor, {}).size() == 5, "charts: none for the temperature without a sensor");

    Readings disks = now;
    History young;
    for (int second = 0; second < 40; second++) // The program is younger than a minute.
    {
        disks.disks = {{L"C:", 5 + second % 8}, {L"D: E:", second > 15 && second < 27 ? 100 : 30}, {}, {L"Disk 3", 50 + second % 3 * 4}};
        disks.disk = 54;
        young.add(disks, second);
    }
    const auto severalDisks = young.charts(disks, {false, true, 60});
    check(severalDisks[4].lines.size() == 3 && severalDisks[4].peak == L"100%" && severalDisks[4].lines[1].name == L"D: E:", "charts: several disks in one");

    // An hour and more with one busy second, 40 minutes of sleep and a second that was left out.
    History hour;
    Readings then;
    then.disks = {{L"C:", 1}};
    for (int second = 0; second < 9000; second++)
    {
        then.cpu = second == 7000 ? 100 : 20 + second / 60 % 15;
        then.gpu = 5;
        then.memory = 60 + second / 500;
        then.celsius = 70 + second / 300 % 9;
        then.disk = then.disks[0].busy = second % 700 < 60 ? 70 : 2;
        then.up = 5e4;
        then.down = second % 1100 < 200 ? 5e6 + second % 3 * 2e6 : 1e4;
        if (second != 8500)
            hour.add(then, second);
    }
    const auto line = [&](int seconds) { return hour.charts(then, {false, true, seconds})[0]; };
    check(hour.size() == 3601 && line(3600).lines[0].heights.size() == 121 && line(300).lines[0].heights.size() == 101, "history: one hour, and no more");
    check(line(3600).peak == L"100%" && line(3600).peakLabel == L"1h Peak" && line(1800).peak == L"34%", "history: a single busy second stays visible for the chosen time");
    const auto hourLine = line(3600).lines[0];
    const auto busiest = std::max_element(hourLine.heights.begin(), hourLine.heights.end()) - hourLine.heights.begin();
    check(hourLine.averages[busiest] < 0.35 && *std::min_element(hourLine.heights.begin(), hourLine.heights.end()) >= 0.2, "history: the area is the average, and one missing second is no gap");
    const auto hourCharts = hour.charts(then, {false, true, 3600});
    hour.add(then, 9000 + 2400);
    const auto slept = line(3600).lines[0].heights;
    check(slept[120] > 0 && slept[60] < 0 && slept[20] > 0 && line(60).lines[0].heights[30] < 0, "history: empty while the PC slept");

    Canvas sheet(1920, 1756);
    int top = 0;
    bool edges = true;
    ULONGLONG slowest = 0;
    struct Case
    {
        const Theme& theme;
        int dpi;
        int anchor; // Where the widget is.
        bool stretched = false;
    };
    for (const Case& shown : {Case{Themes::DARK, 96, 180}, Case{Themes::LIGHT, 96, 1700}, Case{Themes::DARK, 144, 280}, Case{Themes::LIGHT, 192, 380}, Case{Themes::DARK, 96, 181}, Case{Themes::DARK, 96, 181, true},
             Case{Themes::LIGHT, 96, 1700, true}})
    {
        Tooltip tooltip;
        tooltip.create(GetModuleHandleW(nullptr), nullptr);
        const ULONGLONG before = workMs();
        tooltip.show({shown.anchor, 1000, shown.anchor + 60, 1032}, 1000, shown.dpi, shown.theme, Format::tooltip(now, {}), shown.dpi == 144 ? severalDisks : shown.anchor == 181 ? hourCharts : charts, shown.stretched);
        std::vector<HWND> windows = tooltip.chartHandles();
        windows.push_back(tooltip.handle());
        for (const HWND window : windows)
            UpdateWindow(window);
        slowest = (std::max)(slowest, workMs() - before);
        DwmFlush();
        DwmFlush();
        RECT all{};
        GetWindowRect(tooltip.handle(), &all);
        int highest = all.top;
        int leftmost = all.left;
        int rightmost = all.right;
        for (const HWND window : windows)
        {
            RECT area{};
            GetWindowRect(window, &area);
            leftmost = (std::min)(leftmost, static_cast<int>(area.left));
            rightmost = (std::max)(rightmost, static_cast<int>(area.right));
            const Canvas canvas(area.right - area.left, area.bottom - area.top);
            PrintWindow(window, canvas.dc, 2 /* PW_RENDERFULLCONTENT */);
            BitBlt(sheet.dc, area.left, top + area.top - highest, canvas.width, canvas.height, canvas.dc, 0, 0, SRCCOPY);
        }
        if (shown.stretched)
            edges = edges && leftmost == Charts::GAP && rightmost == GetSystemMetrics(SM_CXSCREEN) - Charts::GAP && all.bottom == 1000 - Charts::GAP;
        top += all.bottom - all.top + 12;
        tooltip.hide();
    }
    GdiFlush();
    check(edges, "charts: stretched, with the same gap at both edges and below");
    char what[64];
    sprintf_s(what, "charts: drawn in %llu ms at most", slowest);
    check(slowest < 250, what); // Once a second, and only while they are open.
    save(sheet, "charts.bmp");
}

// The charts open and close one after the other, beginning next to the tooltip, on both sides of the screen.
static void checkWave()
{
    const RECT middle{500, 0, 700, 200};
    const std::vector<RECT> right{{708, 0, 800, 96}, {808, 0, 900, 96}, {908, 0, 1000, 96}, {708, 104, 800, 200}, {808, 104, 900, 200}};
    const std::vector<RECT> left{{100, 0, 292, 200}, {300, 0, 492, 200}};
    check(Charts::order(middle, right) == std::vector<int>{1, 2, 3, 1, 2} && Charts::order(middle, left) == std::vector<int>{2, 1}, "wave: from the tooltip outward, column by column");
    bool sameTime = Charts::reached(5000, 0, true) == 0;
    for (int last = 1; last <= 6; last++)
        for (const bool opening : {true, false})
        {
            const int whole = opening ? Charts::OPEN_MS : Charts::CLOSE_MS;
            sameTime = sameTime && Charts::reached(0, last, opening) == 0 && Charts::reached(whole - 1, last, opening) == last - 1 && Charts::reached(whole, last, opening) == last && Charts::reached(5000, last, opening) == last;
        }
    check(sameTime, "wave: as long for one chart as for six");

    History history;
    const Readings now = busyMinute(history);
    const auto charts = history.charts(now, {});
    bool inOrder = true;
    bool complete = true;
    for (const int anchor : {180, 1700})
    {
        Tooltip tooltip;
        tooltip.create(GetModuleHandleW(nullptr), nullptr);
        const auto open = [&](bool animated) { tooltip.show({anchor, 1000, anchor + 60, 1032}, 1000, 96, Themes::DARK, Format::tooltip(now, {}), charts, false, animated); };
        const auto seen = [&] { // One character for each chart, the nearest first.
            RECT main{};
            GetWindowRect(tooltip.handle(), &main);
            std::vector<std::pair<int, char>> tiles;
            for (const HWND window : tooltip.chartHandles())
            {
                RECT area{};
                GetWindowRect(window, &area);
                tiles.push_back({std::abs(area.left - main.left), IsWindowVisible(window) ? '1' : '0'});
            }
            std::stable_sort(tiles.begin(), tiles.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            std::string text;
            for (const auto& tile : tiles)
                text += tile.second;
            return text;
        };
        const auto watch = [&](const char* wrong) { // Until the wave is over.
            std::string states;
            for (const ULONGLONG end = GetTickCount64() + 500; GetTickCount64() < end; Sleep(2))
            {
                MSG message{};
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                    DispatchMessageW(&message);
                const std::string state = seen();
                inOrder = inOrder && state.find(wrong) == std::string::npos;
                if (!states.ends_with(state))
                    states += " " + state;
            }
            printf("      %s\n", states.c_str());
        };
        const auto all = [&](char wanted) { return seen().find(wanted == '1' ? '0' : '1') == std::string::npos; };
        open(true);
        complete = complete && all('0') && tooltip.visible();
        watch("01");
        complete = complete && all('1');
        tooltip.hide();
        complete = complete && all('1') && !tooltip.visible();
        watch("10");
        complete = complete && all('0');
        open(true);
        watch("01");
        tooltip.hide();
        open(true); // The mouse comes back at once.
        complete = complete && all('1');
        watch("0");
        tooltip.hide();
        watch("10");
        open(false);
        complete = complete && all('1');
        tooltip.hide();
        complete = complete && all('0');
    }
    // What the program holds after many times is the same as after a few.
    Tooltip often;
    often.create(GetModuleHandleW(nullptr), nullptr);
    DWORD held[2][3]{};
    for (int round = 0; round < 45; round++)
    {
        often.show({180, 1000, 240, 1032}, 1000, 96, Themes::DARK, Format::tooltip(now, {}), charts);
        often.hide();
        if (round == 14 || round == 44)
        {
            DWORD* counts = held[round == 44];
            GetProcessHandleCount(GetCurrentProcess(), &counts[0]);
            counts[1] = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            counts[2] = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
        }
    }
    printf("      handles %lu, then %lu, GDI %lu, then %lu, USER %lu, then %lu\n", held[0][0], held[1][0], held[0][1], held[1][1], held[0][2], held[1][2]);
    check(held[1][0] <= held[0][0] + 5 && held[1][1] <= held[0][1] && held[1][2] <= held[0][2], "tooltip and charts: nothing is left behind after closing");
    check(inOrder, "wave: one chart after the other");
    check(complete, "wave: complete, also when the mouse comes back, and all at once without animations");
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

// The list of processes against functions that Microsoft documents, for an app that is known: this one.
static void checkApps()
{
    AppMeter meter;
    TopApps top;
    meter.read(top);
    check(top.cpu == NO_VALUE && top.memory > 0 && !top.memoryName.empty(), "apps: the memory at once, the processor after the second reading");
    meter.forget();
    meter.read(top);
    meter.read(top);
    check(top.cpu == NO_VALUE, "apps: no value after a moment that is too short");
    const unsigned processors = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    std::atomic<bool> run = true;
    std::vector<std::thread> busy;
    for (unsigned i = 0; i < (std::max)(1u, processors / 4); i++) // A quarter of the processor: usually the first then.
        busy.emplace_back([&] { while (run) YieldProcessor(); });
    FILETIME ignored, kernel, user;
    const auto used = [&] {
        GetProcessTimes(GetCurrentProcess(), &ignored, &ignored, &kernel, &user);
        return ((static_cast<ULONGLONG>(kernel.dwHighDateTime) << 32) + kernel.dwLowDateTime + (static_cast<ULONGLONG>(user.dwHighDateTime) << 32) + user.dwLowDateTime) / 1e7;
    };
    meter.forget();
    meter.read(top);
    const double before = used();
    const ULONGLONG start = GetTickCount64();
    Sleep(1000);
    meter.read(top);
    const double expected = 100 * (used() - before) / ((GetTickCount64() - start) / 1000.0) / processors;
    run = false;
    for (std::thread& thread : busy)
        thread.join();
    printf("      %ls %d%% (expected %.1f%%), %ls %ls\n", top.cpuName.c_str(), top.cpu, expected, top.memoryName.c_str(), Format::bytes(top.memory).c_str());
    check(top.cpuName == PRODUCT_NAME ? std::abs(top.cpu - expected) < 3 : top.cpu > expected - 3, "apps: the share of the processor"); // Another one may need even more.

    LARGE_INTEGER first, last, second;
    QueryPerformanceFrequency(&second);
    QueryPerformanceCounter(&first);
    for (int i = 0; i < 20; i++)
        meter.read(top);
    QueryPerformanceCounter(&last);
    printf("      %.1f ms for one reading\n", 1000.0 * (last.QuadPart - first.QuadPart) / second.QuadPart / 20);
}

static void checkLive()
{
    Sampler sampler;
    HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    sampler.start([&] { SetEvent(ready); });
    for (int i = 0; i < 4; i++)
        WaitForSingleObject(ready, 10000);
    check(sampler.latest().top.memory == 0, "live: no apps are read while nobody looks");
    sampler.watchApps(true);
    WaitForSingleObject(ready, 10000);
    check(sampler.latest().top.memory > 0, "live: the app with the most memory at once");
    for (int i = 0; i < 2; i++)
        WaitForSingleObject(ready, 10000);
    const Readings now = sampler.latest();
    const auto charts = sampler.charts({});
    sampler.watchApps(false);
    for (int i = 0; i < 2; i++)
        WaitForSingleObject(ready, 10000);
    check(now.top.cpu >= 0 && now.top.cpu <= 100 && !now.top.cpuName.empty() && sampler.latest().top.memoryName.empty(), "live: top apps, and none after the tooltip has closed");
    sampler.stop();
    for (const TooltipRow& row : Format::tooltip(now, {}))
        printf("      %ls %ls %ls\n", row.label.c_str(), row.detail.c_str(), row.value.c_str());
    check(now.cpu >= 0 && now.cpu <= 100, "live: CPU");
    check(now.memory > 0 && now.memory <= 100 && now.memoryUsed < now.memoryTotal, "live: memory");
    check(now.cores > 0 && now.gigahertz > 0.1 && now.gigahertz < 10, "live: cores and clock");
    check(now.disk >= 0 && now.disk <= 100 && !now.disks.empty(), "live: disk");
    check(charts.size() >= 5 && charts[0].lines[0].heights.back() >= 0, "live: charts");
    check(!now.drives.empty(), "live: at least one drive");
    check(now.up >= 0 && now.down >= 0 && now.upToday >= 0 && now.downToday >= 0, "live: network");
}

int main()
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    checkFormat();
    checkLevels();
    checkWidget();
    checkPlace();
    checkLine();
    checkFahrenheit();
    checkSpeedRoom();
    checkTooltip();
    checkLayout();
    checkCharts();
    checkWave();
    checkAbout();
    checkApps();
    checkLive();
    printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
