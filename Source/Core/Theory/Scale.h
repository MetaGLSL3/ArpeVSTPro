#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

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
    HalfWhole,
    Phrygian,
    Locrian,
    HarmonicMinor,
    PhrygianDominant,
    LydianDominant,
    LydianAugmented,
    MajorPentatonic,
    MinorPentatonic,
    Blues,
    MajorBlues,
    BebopDominant,
    BebopMajor,
    BebopDorian
};

inline constexpr int kScaleTypeCount = 24;

std::uint16_t scaleIntervalMask(ScaleType scale) noexcept;
std::string_view scaleName(ScaleType scale) noexcept;
std::optional<ScaleType> scaleFromName(std::string_view name) noexcept;
}
