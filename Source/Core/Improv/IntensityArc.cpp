#include "Core/Improv/IntensityArc.h"

#include <algorithm>

namespace arpe
{
namespace
{
double interpolate(double from, double to, double amount) noexcept
{
    return from + (to - from) * amount;
}

double unit(double intensity) noexcept
{
    return std::clamp(intensity, 0.0, 1.0);
}
}

double IntensityArc::buildCurve(double position) noexcept
{
    const double clamped = std::clamp(position, 0.0, 1.0);
    if (clamped <= kBuildPeakPosition)
        return interpolate(kBuildStart, kBuildPeak, clamped / kBuildPeakPosition);
    return interpolate(kBuildPeak, kBuildEnd, (clamped - kBuildPeakPosition) / (1.0 - kBuildPeakPosition));
}

double IntensityArc::at(const ImprovSettings& settings, std::int64_t bar) noexcept
{
    if (!settings.build)
        return unit(static_cast<double>(settings.intensity));

    const auto length = static_cast<std::int64_t>(std::clamp(settings.buildBars, kMinimumBuildBars, kMaximumBuildBars));
    const std::int64_t within = ((bar % length) + length) % length;
    return buildCurve(static_cast<double>(within) / static_cast<double>(length));
}

double IntensityArc::densityFactor(double intensity) noexcept
{
    const double value = unit(intensity);
    if (value <= kNeutralIntensity)
        return interpolate(kDensityMinimum, kDensityNeutral, value / kNeutralIntensity);
    return interpolate(kDensityNeutral, kDensityMaximum, (value - kNeutralIntensity) / (1.0 - kNeutralIntensity));
}

double IntensityArc::registerLift(double intensity) noexcept
{
    return kRegisterLift * unit(intensity);
}

double IntensityArc::costScale(double intensity) noexcept
{
    return interpolate(kCostMaximum, kCostMinimum, unit(intensity));
}

double IntensityArc::lengthFactor(double intensity) noexcept
{
    return interpolate(kLengthMaximum, kLengthMinimum, unit(intensity));
}

GridRate IntensityArc::finestRate(GridRate rate, double intensity) noexcept
{
    const double value = unit(intensity);
    GridRate limit = rate;
    if (value < kEighthLimit)
        limit = GridRate::Eighth;
    else if (value < kTripletLimit)
        limit = GridRate::EighthTriplet;
    return beatsPerStep(limit) > beatsPerStep(rate) ? limit : rate;
}
}
