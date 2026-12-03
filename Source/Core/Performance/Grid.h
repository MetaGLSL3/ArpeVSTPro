#pragma once

#include <cmath>
#include <cstdint>

namespace arpe
{
enum class GridRate : std::uint8_t
{
    Quarter,
    QuarterTriplet,
    Eighth,
    DottedEighth,
    EighthTriplet,
    Sixteenth,
    DottedSixteenth,
    SixteenthTriplet,
    ThirtySecond
};

inline constexpr int kGridRateCount = 9;

double beatsPerStep(GridRate rate) noexcept;

struct GridStep
{
    std::int64_t index;
    double ppq;
};

class Grid
{
public:
    static constexpr double kMaximumSwing = 0.75;

    Grid(GridRate rate, double swing) noexcept;

    double stepLength() const noexcept { return length; }
    double stepTime(std::int64_t index) const noexcept;

    template <typename Callback>
    void forEachStep(double ppqStart, double ppqEnd, Callback&& callback) const
    {
        const auto first = static_cast<std::int64_t>(std::floor(ppqStart / length)) - 1;
        const auto last = static_cast<std::int64_t>(std::ceil(ppqEnd / length));

        for (std::int64_t index = first; index <= last; ++index)
        {
            const double time = stepTime(index);
            if (time >= ppqStart && time < ppqEnd)
                callback(GridStep{index, time});
        }
    }

    static int sampleOffset(double eventPpq, double ppqStart, double samplesPerQuarter, int numSamples) noexcept;

private:
    double length;
    double swingDelay;
};
}
