#include "Core/Theory/Note.h"

#include <array>
#include <cstddef>

namespace arpe
{
namespace
{
constexpr std::array<std::string_view, kPitchClasses> kPitchClassNames{
    "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
}

int pitchClassOf(int midiNote) noexcept
{
    const int remainder = midiNote % kPitchClasses;
    return remainder < 0 ? remainder + kPitchClasses : remainder;
}

std::uint16_t transposeMask(std::uint16_t intervalMask, int semitones) noexcept
{
    const unsigned shifted = static_cast<unsigned>(intervalMask & kFullPitchClassMask) << pitchClassOf(semitones);
    return static_cast<std::uint16_t>((shifted | (shifted >> kPitchClasses)) & kFullPitchClassMask);
}

std::string_view pitchClassName(int pitchClass) noexcept
{
    return kPitchClassNames[static_cast<std::size_t>(pitchClassOf(pitchClass))];
}
}
