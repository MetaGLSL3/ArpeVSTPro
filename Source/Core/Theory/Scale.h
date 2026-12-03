#pragma once

#include <cstdint>

namespace arpe
{
enum class ScaleType : std::uint8_t
{
    Ionian,
    Dorian,
    Mixolydian,
    Lydian,
    Aeolian,
    MelodicMinor,
    LocrianNatural2,
    Altered,
    WholeTone,
    WholeHalf,
    HalfWhole
};

inline constexpr int kScaleTypeCount = 11;

std::uint16_t scaleIntervalMask(ScaleType scale) noexcept;
}
