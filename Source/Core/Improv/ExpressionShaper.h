#pragma once

#include <array>
#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Improv/ImprovTypes.h"

namespace arpe
{
struct VelocityInput
{
    double intensity = 0.5;
    double arc = 0.0;
    bool climax = false;
    bool accent = false;
    bool ghost = false;
    double humanize = 0.3;
    double dynamicRange = 1.0;
    float variationDraw = 0.5f;
    float ghostDraw = 0.5f;
};

class ExpressionShaper
{
public:
    static constexpr int kBaseMinimum = 60;
    static constexpr int kBaseRange = 45;
    static constexpr int kArcMaximum = 15;
    static constexpr int kClimaxBoost = 20;
    static constexpr int kAccentBoost = 10;
    static constexpr int kGhostMinimum = 35;
    static constexpr int kGhostSpread = 16;
    static constexpr double kHumanizeVelocity = 8.0;
    static constexpr double kHumanizeMilliseconds = 6.0;
    static constexpr double kStaccatoFactor = 0.35;
    static constexpr double kNormalFactor = 0.85;
    static constexpr double kLegatoOverlapBeats = 10.0 / 12.0;
    static constexpr double kMinimumLength = 1.0 / 24.0;

    static int velocity(const VelocityInput& input) noexcept;
    static double length(ArticulationMode mode, double duration, double gapToNext, double gapAfterNext,
                         bool repeatedNext) noexcept;
    static double humanizeMilliseconds(double humanize, float draw) noexcept;
};
}
