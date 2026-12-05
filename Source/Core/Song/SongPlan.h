#pragma once

#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/Chord.h"

namespace arpe
{
enum class FitStatus : std::uint8_t
{
    Exact,
    Fitted,
    Unreachable
};

struct SongChord
{
    Chord chord;
    std::uint16_t startBar;
    float startBeat;
    float lengthInBeats;
    std::uint8_t sectionIndex;
    SongKey key;
};

struct SongPlan
{
    FixedVector<SongSection, kMaxSongSections> sections;
    FixedVector<SongChord, kMaxSongChords> chords;
    std::uint16_t totalBars = 0;
    std::uint16_t targetBars = 0;
    FitStatus fitStatus = FitStatus::Exact;
    SongKey key{0, SongMode::Major};
};
}
