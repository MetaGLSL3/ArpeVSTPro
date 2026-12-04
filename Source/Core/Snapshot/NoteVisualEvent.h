#pragma once

#include <cstdint>

namespace arpe
{
inline constexpr std::uint8_t kLeadVisualSource = 6;

struct NoteVisualEvent
{
    double ppq;
    float lengthBeats;
    std::uint8_t note;
    std::uint8_t velocity;
    std::uint8_t source;
    std::uint8_t voice;
};
}
