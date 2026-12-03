#pragma once

#include <cstdint>

namespace arpe
{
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
