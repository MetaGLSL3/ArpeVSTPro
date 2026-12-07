#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Improv/ClashChecker.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct SongPlan;

struct ChordSpan
{
    int index = -1;
    double start = 0.0;
    double end = 0.0;
    std::int64_t cycle = 0;
};

struct HarmonicContext
{
    Chord current{};
    Chord previous{};
    Chord next{};
    Chord resolution{};
    Key key{};
    Key previousKey{};
    Key nextKey{};
    ChordFunction function{};
    ChordScale scale{};
    PitchClassClasses classes{};
    ScaleType localMode = ScaleType::Ionian;
    SongMode songMode = SongMode::Major;
    SectionType section = SectionType::Verse;
    int chordIndex = -1;
    int previousChordIndex = -1;
    int nextChordIndex = -1;
    int resolutionChordIndex = -1;
    int sectionIndex = -1;
    int barInSection = -1;
    int barsInSection = 0;
    float sectionIntensity = 0.0f;
    std::int64_t cycle = 0;
    std::uint8_t keyConfidence = 100;
    double chordStartPpq = 0.0;
    double chordEndPpq = 0.0;
    double metricalWeight = 0.0;
    std::uint16_t chordToneMask = 0;
    std::uint16_t guideToneMask = 0;
    std::uint16_t approvedTensionMask = 0;
    std::uint16_t avoidedToneMask = 0;
    std::uint16_t simultaneousPitchClassMask = 0;
    std::uint16_t allowedLimit = kFullPitchClassMask;
    std::uint8_t bassPitchClass = 0;
    std::uint8_t scaleOverride = kAutomaticScale;
    bool hasPreviousChord = false;
    bool hasNextChord = false;
    bool hasResolution = false;
    bool hasSongSection = false;
    bool cadenceApproach = false;
    bool cadenceArrival = false;
    bool sectionCadence = false;
    bool modulation = false;
    bool repeatedHarmony = false;
    bool pedalPoint = false;
    bool vamp = false;
};

class HarmonicContextBuilder
{
public:
    static ChordSpan spanAt(const AnalyzedProgression& source, const SongPlan* songPlan, double ppq) noexcept;
    static bool build(const AnalyzedProgression& source, const SongPlan* songPlan, ImprovStyle style,
                      bool blueNotes, const Meter& meter, double ppq, const SoundingNote* soundingNotes,
                      std::size_t soundingCount, HarmonicContext& context) noexcept;
};
}
