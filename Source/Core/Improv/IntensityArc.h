#pragma once

#include <cstdint>

#include "Core/Performance/Grid.h"
#include "Core/Performance/Improviser.h"

namespace arpe
{
class IntensityArc
{
public:
    static constexpr double kBuildStart = 0.3;
    static constexpr double kBuildPeak = 0.9;
    static constexpr double kBuildPeakPosition = 0.75;
    static constexpr double kBuildEnd = 0.55;
    static constexpr double kDensityMinimum = 0.5;
    static constexpr double kDensityMaximum = 1.6;
    static constexpr double kDensityNeutral = 1.0;
    static constexpr double kNeutralIntensity = 0.5;
    static constexpr double kRegisterLift = 7.0;
    static constexpr double kCostMaximum = 1.3;
    static constexpr double kCostMinimum = 0.7;
    static constexpr double kLengthMaximum = 1.2;
    static constexpr double kLengthMinimum = 0.7;
    static constexpr double kEighthLimit = 0.25;
    static constexpr double kTripletLimit = 0.5;
    static constexpr int kMinimumBuildBars = 8;
    static constexpr int kMaximumBuildBars = 128;

    static double buildCurve(double position) noexcept;
    static double at(const ImprovSettings& settings, std::int64_t bar) noexcept;
    static double densityFactor(double intensity) noexcept;
    static double registerLift(double intensity) noexcept;
    static double costScale(double intensity) noexcept;
    static double lengthFactor(double intensity) noexcept;
    static GridRate finestRate(GridRate rate, double intensity) noexcept;
};
}
