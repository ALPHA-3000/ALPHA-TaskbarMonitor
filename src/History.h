// The last hour of the values that have a chart, and the charts made of it.
#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Format.h"

struct ChartTime
{
    int seconds;
    int step; // Seconds that one point of the chart stands for.
    const wchar_t* text;
    const wchar_t* menu;
};
constexpr ChartTime CHART_TIMES[] = {
    {60, 1, L"1m", L"1 Minute"},
    {300, 3, L"5m", L"5 Minutes"},
    {600, 5, L"10m", L"10 Minutes"},
    {1800, 15, L"30m", L"30 Minutes"},
    {3600, 30, L"1h", L"1 Hour"},
};

struct ChartLine
{
    std::wstring name;
    std::wstring value;
    std::vector<double> heights;  // The peak of each point, 0 to 1, or less than 0 where there is no value.
    std::vector<double> averages; // For the area below the line. Empty for a line without one.
    int tone = 0;                 // See Charts::toneOf().
};

struct Chart
{
    std::wstring title; // Empty when every line has a text row of its own.
    std::wstring value;
    Level level = Level::Normal;
    std::wstring peakLabel;
    std::wstring peak;
    Level peakLevel = Level::Normal;
    double high = 2;     // From this height on a line is amber. 2 is never.
    double critical = 2; // And from this height on red.
    std::vector<ChartLine> lines;
};

class History
{
public:
    // "second" is a clock that also runs while the PC sleeps.
    void add(const Readings& now, long long second)
    {
        Moment moment{number(now.cpu), number(now.gpu), number(now.memory), number(now.celsius), {}, static_cast<float>(now.up), static_cast<float>(now.down)};
        for (size_t i = 0; i < MOST_DISKS; i++)
            moment.disks[i] = number(i < now.disks.size() ? now.disks[i].busy : NO_VALUE);
        if (!moments.empty() && second <= last)
        {
            moments.back() = moment;
            return;
        }
        if (!moments.empty())
        {
            // A reading takes a little longer than a second, so now and then a second is left out. A long gap stays empty.
            const long long missing = (std::min)(second - last - 1, SECONDS);
            const Moment between = missing <= 3 ? moments.back() : nothing();
            moments.insert(moments.end(), static_cast<size_t>(missing), between);
        }
        moments.push_back(moment);
        last = second;
        if (moments.size() > SECONDS + 1) // One more than seconds, for both ends.
            moments.erase(moments.begin(), moments.end() - (SECONDS + 1));
    }

    size_t size() const { return moments.size(); }

    std::vector<Chart> charts(const Readings& now, const Options& options) const
    {
        constexpr double HOTTEST = 110;      // Top of the temperature chart, in Celsius.
        constexpr double QUIET = 100 * 1024; // Bytes per second. A smaller peak does not fill the chart, or silence would look busy.
        std::vector<Chart> result;
        const auto time = std::find_if(std::begin(CHART_TIMES), std::end(CHART_TIMES), [&](const ChartTime& one) { return one.seconds == options.chartSeconds; });
        if (time == std::end(CHART_TIMES) || moments.empty())
            return result;
        const std::wstring peakLabel = std::wstring(time->text) + L" Peak";
        const auto percentText = [](int percent) { return Format::whole(percent, L"%"); };

        const auto percent = [&](const wchar_t* title, int current, const auto& value) {
            const Curve curve = curveOf(*time, value);
            const int peak = static_cast<int>(curve.highest);
            // The colors begin between 80% and 81%, and between 90% and 91%, as in percentLevel().
            result.push_back({title, percentText(current), Format::percentLevel(current), peakLabel, percentText(peak), Format::percentLevel(peak), 0.805, 0.905,
                {{L"", L"", share(curve.peaks, 100), share(curve.averages, 100)}}});
        };
        percent(L"CPU", now.cpu, [](const Moment& moment) { return moment.cpu; });
        percent(L"GPU", now.gpu, [](const Moment& moment) { return moment.gpu; });
        percent(L"Memory", now.memory, [](const Moment& moment) { return moment.memory; });
        if (now.celsius != NO_VALUE)
        {
            const Curve curve = curveOf(*time, [](const Moment& moment) { return moment.celsius; });
            const int peak = static_cast<int>(curve.highest);
            const wchar_t* unit = options.fahrenheit ? L"\u00B0F" : L"\u00B0C";
            result.push_back({L"Temperature", Format::whole(Format::temperature(now.celsius, options), unit), Format::temperatureLevel(now.celsius), peakLabel,
                Format::whole(Format::temperature(peak, options), unit), Format::temperatureLevel(peak), 2, 99.5 / HOTTEST,
                {{L"", L"", share(curve.peaks, HOTTEST), share(curve.averages, HOTTEST)}}});
        }
        percent(L"Disk Activity", now.disk, [](const Moment& moment) { return *std::max_element(moment.disks.begin(), moment.disks.end()); });
        std::vector<ChartLine> disks;
        for (size_t i = 0; i < (std::min)(now.disks.size(), MOST_DISKS); i++)
            if (now.disks[i].busy != NO_VALUE)
                disks.push_back({now.disks[i].name, percentText(now.disks[i].busy), share(curveOf(*time, [i](const Moment& moment) { return moment.disks[i]; }).peaks, 100), {},
                    static_cast<int>(disks.size())});
        if (disks.size() > 1)
            result.back().lines = std::move(disks);

        const Curve up = curveOf(*time, [](const Moment& moment) { return moment.up; });
        const Curve down = curveOf(*time, [](const Moment& moment) { return moment.down; });
        const double peak = (std::max)(up.highest, down.highest);
        const double top = (std::max)(peak, QUIET);
        result.push_back({L"", L"", Level::Normal, peakLabel, Format::bytes((std::max)(peak, 0.0), L"/s"), Level::Normal, 2, 2,
            {{L"Upload", Format::bytes(now.up, L"/s"), share(up.peaks, top), {}, 1},
                {L"Download", Format::bytes(now.down, L"/s"), share(down.peaks, top), share(down.averages, top)}}});
        if (!options.colors)
            for (Chart& chart : result)
            {
                chart.level = chart.peakLevel = Level::Normal;
                chart.high = chart.critical = 2;
            }
        return result;
    }

private:
    static constexpr long long SECONDS = 3600;
    static constexpr size_t MOST_DISKS = 8;

    // The values of one second. Small, because there are 3600 of them.
    struct Moment
    {
        short cpu;
        short gpu;
        short memory;
        short celsius;
        std::array<short, MOST_DISKS> disks;
        float up;
        float down;
    };

    // The points of a chart from left to right, less than 0 where there is no value.
    struct Curve
    {
        std::vector<double> peaks;
        std::vector<double> averages;
        double highest = NO_VALUE;
    };

    static short number(int value) { return static_cast<short>(value); }

    static Moment nothing()
    {
        Moment moment{NO_VALUE, NO_VALUE, NO_VALUE, NO_VALUE, {}, NO_VALUE, NO_VALUE};
        moment.disks.fill(NO_VALUE);
        return moment;
    }

    // The points stand at fixed times, so the curve moves to the left without changing its shape.
    template <typename Value>
    Curve curveOf(const ChartTime& time, const Value& value) const
    {
        const int points = time.seconds / time.step + 1;
        Curve curve{std::vector<double>(points, NO_VALUE), std::vector<double>(points, 0)};
        std::vector<int> counts(points, 0);
        for (size_t back = 0; back < moments.size(); back++)
        {
            const long long point = points - 1 - (last / time.step - (last - static_cast<long long>(back)) / time.step);
            if (point < 0)
                break;
            const double one = static_cast<double>(value(moments[moments.size() - 1 - back]));
            if (one < 0)
                continue;
            curve.peaks[point] = (std::max)(curve.peaks[point], one);
            curve.averages[point] += one;
            counts[point]++;
        }
        for (int i = 0; i < points; i++)
        {
            curve.averages[i] = counts[i] == 0 ? NO_VALUE : curve.averages[i] / counts[i];
            curve.highest = (std::max)(curve.highest, curve.peaks[i]);
        }
        return curve;
    }

    static std::vector<double> share(std::vector<double> values, double top)
    {
        for (double& value : values)
            value /= top;
        return values;
    }

    std::vector<Moment> moments; // One a second, the newest at the end.
    long long last = 0;          // The second of the newest.
};
