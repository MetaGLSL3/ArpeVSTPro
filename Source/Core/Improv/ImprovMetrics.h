#pragma once

#include <cstddef>

#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct MetricNote
{
    double ppq = 0.0;
    double length = 0.0;
    int pitch = 0;
    int phrase = 0;
    bool line = false;
    bool finalNote = false;
};

struct MetricWindow
{
    double startPpq = 0.0;
    double endPpq = 0.0;
    int low = 0;
    int high = 127;
    Meter meter{};
    bool blueNotes = false;
};

struct ImprovReport
{
    int notes = 0;
    int repairs = 0;
    int wrongNotes = 0;
    int strongNotes = 0;
    int strongChordTones = 0;
    int chordChanges = 0;
    int changeTargets = 0;
    int chromaticNotes = 0;
    int unresolvedChromatic = 0;
    int leaps = 0;
    int recoveredLeaps = 0;
    int outOfRange = 0;
    int intervals = 0;
    double meanInterval = 0.0;
    int maximumInterval = 0;
    int registerCoverage = 0;
    double onsetsPerBar = 0.0;
    double rhythmicEntropy = 0.0;
    double motifRecurrence = 0.0;
    int phraseCount = 0;
    double meanPhraseBeats = 0.0;
    double silenceRatio = 0.0;
};

class ImprovMetrics
{
public:
    static constexpr double kStrongWeight = Meter::kBeatWeight;
    static constexpr int kLeapSize = 5;
    static constexpr int kRecoveryStep = 2;
    static constexpr double kChangeWindowBeats = 0.5;
    static constexpr double kRecurrenceSimilarity = 0.6;
    static constexpr int kTicksPerBeat = 12;
    static constexpr int kMaxPhrases = 512;
    static constexpr int kMaxPhraseTicks = 256;
    static constexpr int kMaxBarTicks = 192;

    static double rhythmicSimilarity(const int* firstTicks, std::size_t firstCount, const int* secondTicks,
                                     std::size_t secondCount) noexcept;
    static double contourSimilarity(const int* firstPitches, std::size_t firstCount, const int* secondPitches,
                                    std::size_t secondCount) noexcept;
    static ImprovReport analyse(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                                const MetricWindow& window) noexcept;
};
}
