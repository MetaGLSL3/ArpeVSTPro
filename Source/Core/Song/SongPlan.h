#pragma once

#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Song/SongSettings.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/HarmonicAnalysis.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class FitStatus : std::uint8_t
{
    Exact,
    Fitted,
    Unreachable
};

enum class ChordTransition : std::uint8_t
{
    DominantResolution,
    Plagal,
    Deceptive,
    StepUp,
    StepDown,
    Chromatic,
    Pivot,
    Repeat
};

inline constexpr int kChordTransitionCount = 8;

struct SongChord
{
    Chord chord;
    std::uint16_t startBar;
    float startBeat;
    float lengthInBeats;
    std::uint8_t sectionIndex;
    SongKey key;
    ChordFunction function{};
    ChordTransition transition = ChordTransition::Repeat;
    std::uint8_t scale = kAutomaticScale;
};

struct SongPlan
{
    FixedVector<SongSection, kMaxSongSections> sections;
    FixedVector<SongChord, kMaxSongChords> chords;
    std::uint16_t totalBars = 0;
    std::uint16_t targetBars = 0;
    FitStatus fitStatus = FitStatus::Exact;
    SongKey key{0, SongMode::Major};
    SongEnd end = SongEnd::Stop;
    bool blues = false;
    Meter meter{};
    FixedVector<std::uint16_t, kMaxSongSections + 1> sectionStarts;
    FixedVector<std::uint16_t, kMaxSongBars> barChords;
};
}
