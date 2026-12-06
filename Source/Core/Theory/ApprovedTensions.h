#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Theory/ChordQuality.h"
#include "Core/Theory/Note.h"

namespace arpe
{
inline constexpr std::array<std::uint16_t, kChordQualityCount> kApprovedTensions{{
    intervalMask({2, 9}),
    intervalMask({2, 5, 9}),
    intervalMask({2, 5, 8}),
    intervalMask({2, 6}),
    intervalMask({9}),
    intervalMask({2, 9}),
    intervalMask({2}),
    intervalMask({2, 5}),
    intervalMask({2, 9}),
    intervalMask({2, 9}),
    intervalMask({2, 9}),
    intervalMask({3, 6, 9}),
    intervalMask({1, 3, 6, 8}),
    intervalMask({2, 9}),
    intervalMask({2, 5, 9}),
    intervalMask({2, 5, 9}),
    intervalMask({5, 8}),
    intervalMask({2, 5, 8, 11}),
}};

inline constexpr std::uint16_t kAlteredIntervals = intervalMask({1, 3, 6, 8});

constexpr std::uint16_t approvedTensionIntervals(ChordQuality quality) noexcept
{
    return kApprovedTensions[static_cast<std::size_t>(quality)];
}
}
