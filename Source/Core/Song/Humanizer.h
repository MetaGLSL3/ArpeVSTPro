#pragma once

#include <cstdint>

#include "Core/Parts/PartId.h"

namespace arpe
{
class Humanizer
{
public:
    static constexpr double kMaximumHumanizeMs = 12.0;
    static constexpr double kHalfSpread = kMaximumHumanizeMs / 2.0;
    static constexpr int kPartShift = 16;

    static double offsetMs(std::uint64_t seed, int bar, PartId part, int tick, float humanize) noexcept;
};
}
