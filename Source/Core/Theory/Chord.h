#pragma once

#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Theory/ChordQuality.h"

namespace arpe
{
enum class ToneRole : std::uint8_t
{
    Root,
    Second,
    Third,
    Fourth,
    Fifth,
    Sixth,
    Seventh,
    Ninth,
    Eleventh,
    Thirteenth
};

struct Chord
{
    std::uint8_t root;
    std::uint8_t bass;
    ChordQuality quality;

    friend bool operator==(const Chord&, const Chord&) = default;
};

inline constexpr std::uint8_t kAutomaticScale = 0xFF;

struct ChordSlot
{
    Chord chord;
    float lengthInBeats;
    std::uint8_t scale = kAutomaticScale;
};

struct Progression
{
    FixedVector<ChordSlot, kMaxChords> slots;
    std::uint32_t revision;
};

using ChordTones = FixedVector<std::uint8_t, kMaxChordTones>;

std::uint16_t pitchClassMask(const Chord& chord) noexcept;
std::uint16_t scaleMask(const Chord& chord) noexcept;
std::uint16_t tensionMask(const Chord& chord) noexcept;
std::uint16_t avoidMask(const Chord& chord) noexcept;
ToneRole roleOf(const Chord& chord, int pitchClass) noexcept;
ChordTones requiredTones(const Chord& chord) noexcept;
}
