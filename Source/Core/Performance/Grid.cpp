#include "Core/Performance/Grid.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace arpe
{
namespace
{
constexpr double kSwingDivisor = 3.0;

constexpr std::array<double, kGridRateCount> kBeatsPerStep{
    1.0, 2.0 / 3.0, 1.0 / 2.0, 3.0 / 4.0, 1.0 / 3.0, 1.0 / 4.0, 3.0 / 8.0, 1.0 / 6.0, 1.0 / 8.0};

bool isOffbeat(std::int64_t index) noexcept
{
    return index % 2 != 0;
}
}

double beatsPerStep(GridRate rate) noexcept
{
    return kBeatsPerStep[static_cast<std::size_t>(rate)];
}

Grid::Grid(GridRate rate, double swing) noexcept
    : length(beatsPerStep(rate)), swingDelay(std::clamp(swing, 0.0, kMaximumSwing) * beatsPerStep(rate) / kSwingDivisor)
{
}

double Grid::stepTime(std::int64_t index) const noexcept
{
    return static_cast<double>(index) * length + (isOffbeat(index) ? swingDelay : 0.0);
}

int Grid::sampleOffset(double eventPpq, double ppqStart, double samplesPerQuarter, int numSamples) noexcept
{
    if (numSamples <= 0)
        return 0;

    const auto offset = std::llround((eventPpq - ppqStart) * samplesPerQuarter);
    return static_cast<int>(std::clamp<long long>(offset, 0, numSamples - 1));
}
}
