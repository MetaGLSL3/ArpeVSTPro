#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
inline constexpr std::size_t kMetricNoteClassCount =
    static_cast<std::size_t>(NoteClass::Chromatic) + static_cast<std::size_t>(1);
inline constexpr std::size_t kMaxPhraseMetricSlices = 128;
inline constexpr std::size_t kMaxChordMetricSlices = 256;

struct MetricNote
{
    double ppq = 0.0;
    double length = 0.0;
    int pitch = 0;
    int phrase = 0;
    bool line = false;
    bool finalNote = false;
};

struct ImprovMetricSlice
{
    int phraseIndex = -1;
    int chordIndex = -1;
    int chordCycle = -1;
    double startPpq = 0.0;
    double endPpq = 0.0;
    int notes = 0;
    int stableNotes = 0;
    int targetOpportunities = 0;
    int targetHits = 0;
    int resolvedChromatic = 0;
    int unresolvedChromatic = 0;
    int phraseEndings = 0;
    int stablePhraseEndings = 0;
    int registerLow = 127;
    int registerHigh = 0;
    double metricalStrengthSum = 0.0;
    double soundingBeats = 0.0;
    double stableDurationBeats = 0.0;
    double noteDensity = 0.0;
    double silenceRatio = 1.0;
    double rhythmicEntropy = 0.0;
    bool repeatedMaterial = false;
    std::array<int, kMetricNoteClassCount> onsetRoleCounts{};
    std::array<double, kMetricNoteClassCount> durationRoleBeats{};
};

enum class ImprovFailureRule : std::uint8_t
{
    None,
    InvalidTiming,
    OutOfRange,
    AvoidOnStrongBeat,
    UnresolvedChromatic,
    MissedChordChangeTarget,
    UnstablePhraseEnding
};

struct ImprovFailureTrace
{
    ImprovFailureRule rule = ImprovFailureRule::None;
    double ppq = 0.0;
    int phraseIndex = -1;
    int chordIndex = -1;
    int chordCycle = -1;
    int pitch = -1;
    NoteClass role = NoteClass::Chromatic;
    double scoreContribution = 0.0;
    bool valid = false;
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
    int windowNotes = 0;
    int timingErrors = 0;
    int outOfWindowNotes = 0;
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
    double interPhraseSilenceRatio = 1.0;
    int harmonicTargetOpportunities = 0;
    int harmonicTargetHits = 0;
    int harmonicTargetMisses = 0;
    int resolvedChromatic = 0;
    int keyDriftNotes = 0;
    int phraseEndings = 0;
    int stablePhraseEndings = 0;
    int repeatedPhrases = 0;
    double meanMetricalStrength = 0.0;
    double soundingDurationBeats = 0.0;
    double stableDurationBeats = 0.0;
    double harmonicCompatibility = 0.0;
    std::array<int, kMetricNoteClassCount> onsetRoleCounts{};
    std::array<double, kMetricNoteClassCount> durationRoleBeats{};
    std::array<ImprovMetricSlice, kMaxPhraseMetricSlices> phraseReports{};
    std::array<ImprovMetricSlice, kMaxChordMetricSlices> chordReports{};
    std::size_t phraseReportCount = 0;
    std::size_t chordReportCount = 0;
    bool slicesTruncated = false;
    ImprovFailureTrace firstFailure{};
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

    static const char* noteClassName(NoteClass noteClass) noexcept;
    static const char* failureRuleName(ImprovFailureRule rule) noexcept;
    static double rhythmicSimilarity(const int* firstTicks, std::size_t firstCount, const int* secondTicks,
                                     std::size_t secondCount) noexcept;
    static double contourSimilarity(const int* firstPitches, std::size_t firstCount, const int* secondPitches,
                                    std::size_t secondCount) noexcept;
    static ImprovReport analyse(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                                const MetricWindow& window) noexcept;
};
}
