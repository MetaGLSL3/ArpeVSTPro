#pragma once

#include <array>
#include <cstdint>

#include "Core/Theory/Chord.h"
#include "Core/Theory/HarmonicAnalysis.h"
#include "Core/Theory/Note.h"

namespace arpe
{
struct AnalyzedProgression
{
    Progression progression;
    HarmonicAnalysis analysis;
    std::uint16_t allowedLimit = kFullPitchClassMask;
};

class KeyAnalyzer
{
public:
    static constexpr int kChangeCost = 6;
    static constexpr int kLiveChangeCost = 8;
    static constexpr int kLiveWindow = 8;
    static constexpr int kWindowRadius = 2;
    static constexpr int kChordToneInKey = 2;
    static constexpr int kChordToneOutOfKey = -3;
    static constexpr int kDominantResolution = 4;
    static constexpr int kSupertonicDominant = 3;
    static constexpr int kTonicChord = 2;

    static HarmonicAnalysis analyze(const Progression& progression) noexcept;
    static void chooseKeys(const Chord* chords, int count, int changeCost, Key* keys) noexcept;
    static int score(const Chord* chords, int count, int index, Key key) noexcept;
    static Key keyOfIndex(int keyIndex) noexcept;
};

class LiveKeyTracker
{
public:
    void reset() noexcept;
    void push(const Chord& chord) noexcept;
    bool hasKey() const noexcept { return count > 0; }
    Key key() const noexcept { return current; }
    int chordCount() const noexcept { return count; }

private:
    std::array<Chord, KeyAnalyzer::kLiveWindow> history{};
    int count = 0;
    Key current{};
};
}
