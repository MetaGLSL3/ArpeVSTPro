#include "Core/Improv/ExpressionShaper.h"

#include <algorithm>
#include <cmath>

namespace arpe
{
namespace
{
constexpr int kLowestVelocity = 1;
constexpr int kHighestVelocity = 127;
constexpr double kHalf = 0.5;
}

int ExpressionShaper::velocity(const VelocityInput& input) noexcept
{
    const double spread = std::clamp(input.humanize, 0.0, 1.0) * kHumanizeVelocity;
    const double variation = (static_cast<double>(input.variationDraw) * 2.0 - 1.0) * spread;

    if (input.ghost)
    {
        const int ghost = kGhostMinimum + static_cast<int>(input.ghostDraw * static_cast<float>(kGhostSpread - 1) + kHalf);
        return std::clamp(ghost + static_cast<int>(std::lround(variation)), kLowestVelocity, kHighestVelocity);
    }

    const double range = std::clamp(input.dynamicRange, 0.0, 2.0);
    double value = kBaseMinimum + kBaseRange * std::clamp(input.intensity, 0.0, 1.0);
    value += kArcMaximum * std::clamp(input.arc, 0.0, 1.0) * range;
    if (input.accent)
        value += kAccentBoost * range;
    if (input.climax)
        value += kClimaxBoost;
    value += variation;
    return std::clamp(static_cast<int>(std::lround(value)), kLowestVelocity, kHighestVelocity);
}

double ExpressionShaper::length(ArticulationMode mode, double duration, double gapToNext, double gapAfterNext,
                                bool repeatedNext) noexcept
{
    switch (mode)
    {
    case ArticulationMode::Staccato:
        return std::max(duration * kStaccatoFactor, kMinimumLength);
    case ArticulationMode::Normal:
        return std::max(duration * kNormalFactor, kMinimumLength);
    case ArticulationMode::Legato:
        break;
    }

    if (repeatedNext || gapToNext <= 0.0)
        return std::max(duration * kNormalFactor, kMinimumLength);
    const double overlap = std::min(kLegatoOverlapBeats, gapAfterNext > 0.0 ? gapAfterNext * kHalf : kLegatoOverlapBeats);
    return std::max(gapToNext + overlap, kMinimumLength);
}

double ExpressionShaper::humanizeMilliseconds(double humanize, float draw) noexcept
{
    return (static_cast<double>(draw) * 2.0 - 1.0) * std::clamp(humanize, 0.0, 1.0) * kHumanizeMilliseconds;
}
}
