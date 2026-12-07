#pragma once

#include <array>
#include <cstdint>

#include "Core/Constants.h"

namespace arpe
{
struct Key
{
    std::uint8_t root = 0;
    bool minor = false;

    friend bool operator==(const Key&, const Key&) = default;
};

inline constexpr int kKeyCount = 24;

struct ChordFunction
{
    std::uint8_t interval = 0;
    std::uint8_t degree = 1;
    bool secondaryDominant = false;
    bool tritoneSubstitute = false;
    bool backdoorDominant = false;
    bool bluesDominant = false;
    std::int16_t resolvesTo = -1;

    friend bool operator==(const ChordFunction&, const ChordFunction&) = default;
};

struct HarmonicAnalysis
{
    std::array<Key, kMaxChords> keys{};
    std::array<std::uint8_t, kMaxChords> keyConfidence{};
    std::array<ChordFunction, kMaxChords> functions{};
    std::uint16_t chordCount = 0;
    bool bluesLike = false;
};
}
