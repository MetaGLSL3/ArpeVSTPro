#pragma once

#include <array>
#include <cstdint>

#include "Core/Theory/Chord.h"
#include "Core/Theory/HarmonicAnalysis.h"
#include "Core/Theory/Scale.h"

namespace arpe
{
enum class NoteClass : std::uint8_t
{
    ChordTone,
    GuideTone,
    Tension,
    Avoid,
    Passing,
    Blue,
    Chromatic
};

struct ChordScale
{
    ScaleType scale = ScaleType::Ionian;
    bool blueNotes = false;
    std::uint16_t mask = 0;
};

using PitchClassClasses = std::array<NoteClass, kPitchClasses>;

class ChordScaleSelector
{
public:
    static ChordScale select(const Chord& chord, const ChordFunction& function, Key key,
                             const Chord* target) noexcept;
    static ChordScale select(const ChordSlot& slot, const ChordFunction& function, Key key,
                             const Chord* target) noexcept;
    static PitchClassClasses classify(const Chord& chord, const ChordScale& scale) noexcept;
    static std::uint16_t guideToneMask(const Chord& chord) noexcept;
    static NoteClass classOf(const PitchClassClasses& classes, int note) noexcept;
};
}
