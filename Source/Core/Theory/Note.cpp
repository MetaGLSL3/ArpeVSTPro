#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kSemitonesPerOctave = 12;
}

int pitchClassOf(int midiNote) noexcept
{
    const int remainder = midiNote % kSemitonesPerOctave;
    return remainder < 0 ? remainder + kSemitonesPerOctave : remainder;
}
}
