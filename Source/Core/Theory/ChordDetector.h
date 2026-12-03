#pragma once

#include <cstdint>
#include <optional>

#include "Core/Theory/Chord.h"

namespace arpe
{
class ChordDetector
{
public:
    static std::optional<Chord> detect(std::uint16_t heldPitchClassMask, int lowestNote) noexcept;
};
}
