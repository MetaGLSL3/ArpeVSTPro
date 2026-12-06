#pragma once

#include <cstdint>

#include "Core/Band/DrumEngine.h"
#include "Core/Band/DrumKit.h"
#include "Core/Song/BarContext.h"

namespace arpe
{
enum class FillKind : std::uint8_t
{
    None,
    ShortSnare,
    QuarterFill,
    HalfBar,
    FullBar,
    SnareBuild,
    TomCascade,
    StopTime,
    FlamBreak
};

inline constexpr int kFillKindCount = 9;

class FillPlanner
{
public:
    static constexpr int kQuarterTicks = DrumKit::kTicksPerQuarter;
    static constexpr int kSixteenthTicks = kQuarterTicks / 4;
    static constexpr int kEighthTicks = kQuarterTicks / 2;
    static constexpr int kThirtySecondTicks = kQuarterTicks / 8;
    static constexpr int kBuildFirstVelocity = 60;
    static constexpr int kBuildLastVelocity = 118;
    static constexpr int kFillFirstVelocity = 76;
    static constexpr int kFillLastVelocity = 116;
    static constexpr double kEighthStageEnd = 0.5;
    static constexpr double kSixteenthStageEnd = 0.75;

    static FillKind kindOf(const BarContext& context, FillStyle style, std::uint64_t seed, std::int64_t bar) noexcept;
    static FillKind upgrade(FillKind kind) noexcept;
    static int lengthTicks(FillKind kind, int barTicks) noexcept;
    static int startTick(FillKind kind, int barTicks) noexcept;
    static int lastHitTick(int barTicks) noexcept;
    static bool isFill(FillKind kind) noexcept;
    static void apply(FillKind kind, const BarContext& context, int barTicks, KitBar& kit) noexcept;
};
}
