#pragma once

#include <cstdint>
#include <initializer_list>
#include <string_view>

#include "Core/Constants.h"

namespace arpe
{
inline constexpr std::uint16_t kFullPitchClassMask = static_cast<std::uint16_t>((1u << kPitchClasses) - 1u);

int pitchClassOf(int midiNote) noexcept;
std::uint16_t transposeMask(std::uint16_t intervalMask, int semitones) noexcept;
std::string_view pitchClassName(int pitchClass) noexcept;

constexpr std::uint16_t intervalMask(std::initializer_list<int> intervals) noexcept
{
    unsigned mask = 0;
    for (const int interval : intervals)
        mask |= 1u << interval;
    return static_cast<std::uint16_t>(mask);
}
}
