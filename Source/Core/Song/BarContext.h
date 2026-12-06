#pragma once

#include <array>
#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Song/SongPlan.h"
#include "Core/Song/SongTypes.h"
#include "Core/Song/TransitionPlanner.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
inline constexpr int kMaxBarChordChanges = 4;

struct BarChordChange
{
    double beat;
    Chord chord;
    std::uint16_t chordIndex;
};

struct BarContext
{
    bool active = false;
    int bar = 0;
    SectionType sectionType = SectionType::Verse;
    std::uint8_t sectionIndex = 0;
    std::uint16_t barInSection = 0;
    std::uint16_t barsInSection = 0;
    bool hasNextSection = false;
    SectionType nextSection = SectionType::Verse;
    float intensityStart = 0.0f;
    float intensityEnd = 0.0f;
    TransitionKind transitionOut = TransitionKind::None;
    DrumTransition drumTransition = DrumTransition::None;
    std::uint8_t transitionBarsLeft = 0;
    std::uint8_t transitionBars = 0;
    std::uint8_t drumSpanBeats = 0;
    std::uint16_t chordIndex = 0;
    Chord chord{};
    Chord nextChord{};
    double beatsUntilChange = 0.0;
    FixedVector<BarChordChange, kMaxBarChordChanges> chordChanges;
    ChordTransition transition = ChordTransition::Repeat;
    bool isFirstBarOfSong = false;
    bool isLastBarOfSong = false;
    SongKey key{0, SongMode::Major};
};

class AttackMap
{
public:
    static constexpr int kTicksPerQuarter = 48;
    static constexpr int kMaximumTicks = 576;
    static constexpr int kWordBits = 64;
    static constexpr int kWordCount = kMaximumTicks / kWordBits;

    static int ticksPerBar(const Meter& meter) noexcept;
    static int tickOf(double beatInBar) noexcept;

    void reset(const Meter& meter) noexcept;
    void mark(double beatInBar) noexcept;
    void markTick(int tick) noexcept;
    bool has(int tick) const noexcept;
    int size() const noexcept
    {
        return ticks;
    }
    int count() const noexcept;

private:
    std::array<std::uint64_t, kWordCount> words{};
    int ticks = 0;
};
}
