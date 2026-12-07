#include "Core/Improv/ImprovMetrics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "Core/Improv/PhrasePlanner.h"
#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
int signOf(int value) noexcept
{
    return (value > 0) - (value < 0);
}

bool contains(const int* values, std::size_t count, int value) noexcept
{
    return std::find(values, values + count, value) != values + count;
}

constexpr double kEpsilon = 1.0e-6;

PitchClassClasses classesAt(const AnalyzedProgression& source, double ppq, bool blueNotes) noexcept
{
    const ChordSpan span = ProgressionTimeline::at(source.progression, ppq);
    const auto index = static_cast<std::size_t>(std::max(span.index, 0));
    const Chord& chord = source.progression.slots[index].chord;
    const ChordFunction& function = source.analysis.functions[index];
    const Chord* target = function.resolvesTo >= 0
                              ? &source.progression.slots[static_cast<std::size_t>(function.resolvesTo)].chord
                              : nullptr;
    ChordScale scale = ChordScaleSelector::select(source.progression.slots[index], function, source.analysis.keys[index],
                                                   target);
    if (blueNotes && (isDominantType(chord.quality) || isMinorType(chord.quality)))
        scale.blueNotes = true;
    return ChordScaleSelector::classify(chord, scale);
}

bool isStable(NoteClass noteClass) noexcept
{
    return noteClass == NoteClass::ChordTone || noteClass == NoteClass::GuideTone;
}

int tickOf(double beats) noexcept
{
    return static_cast<int>(std::lround(beats * ImprovMetrics::kTicksPerBeat));
}

struct PhraseSpan
{
    std::size_t first = 0;
    std::size_t last = 0;
    double start = 0.0;
    double end = 0.0;
    int id = -1;
};

int phraseTicks(const MetricNote* notes, const PhraseSpan& span, int* ticks) noexcept
{
    int count = 0;
    for (std::size_t index = span.first; index <= span.last && count < ImprovMetrics::kMaxPhraseTicks; ++index)
        ticks[count++] = tickOf(notes[index].ppq - notes[span.first].ppq);
    return count;
}

int phrasePitches(const MetricNote* notes, const PhraseSpan& span, int* pitches) noexcept
{
    int count = 0;
    for (std::size_t index = span.first; index <= span.last && count < ImprovMetrics::kMaxPhraseTicks; ++index)
        pitches[count++] = notes[index].pitch;
    return count;
}

void countLines(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                const MetricWindow& window, ImprovReport& report) noexcept
{
    long long intervalSum = 0;
    for (std::size_t index = 0; index < count; ++index)
    {
        const MetricNote& note = notes[index];
        const auto classes = classesAt(source, note.ppq, window.blueNotes);
        const NoteClass noteClass = ChordScaleSelector::classOf(classes, note.pitch);
        const bool nextInPhrase = index + 1 < count && notes[index + 1].phrase == note.phrase;
        const bool previousInPhrase = index > 0 && notes[index - 1].phrase == note.phrase;

        if (window.meter.metricWeight(note.ppq) >= ImprovMetrics::kStrongWeight - kEpsilon)
        {
            ++report.strongNotes;
            report.strongChordTones += isStable(noteClass) ? 1 : 0;
        }
        if (noteClass == NoteClass::Chromatic && !note.finalNote)
        {
            ++report.chromaticNotes;
            const bool resolved = nextInPhrase && std::abs(notes[index + 1].pitch - note.pitch) == 1;
            report.unresolvedChromatic += resolved ? 0 : 1;
        }
        report.outOfRange += note.pitch < window.low || note.pitch > window.high ? 1 : 0;

        if (!previousInPhrase)
            continue;
        const int move = note.pitch - notes[index - 1].pitch;
        const int size = std::abs(move);
        ++report.intervals;
        intervalSum += size;
        report.maximumInterval = std::max(report.maximumInterval, size);
        if (size > ImprovMetrics::kLeapSize && note.line && nextInPhrase && notes[index + 1].line)
        {
            ++report.leaps;
            const int next = notes[index + 1].pitch - note.pitch;
            const bool opposite = (next > 0) != (move > 0) && std::abs(next) >= 1 &&
                                  std::abs(next) <= ImprovMetrics::kRecoveryStep;
            report.recoveredLeaps += opposite ? 1 : 0;
        }
    }
    report.meanInterval = report.intervals > 0 ? static_cast<double>(intervalSum) / report.intervals : 0.0;
}

void countChanges(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                  const MetricWindow& window, ImprovReport& report) noexcept
{
    double cursor = window.startPpq;
    while (cursor < window.endPpq - kEpsilon)
    {
        const ChordSpan span = ProgressionTimeline::at(source.progression, cursor);
        if (span.index < 0 || span.end <= cursor)
            return;
        const double change = span.start;
        cursor = span.end;
        if (change <= window.startPpq + kEpsilon)
            continue;

        const MetricNote* nearest = nullptr;
        for (std::size_t index = 0; index < count; ++index)
        {
            const double distance = std::abs(notes[index].ppq - change);
            if (distance < ImprovMetrics::kChangeWindowBeats - kEpsilon &&
                (nearest == nullptr || distance < std::abs(nearest->ppq - change)))
                nearest = &notes[index];
        }
        if (nearest == nullptr)
            continue;
        ++report.chordChanges;
        const auto classes = classesAt(source, change, window.blueNotes);
        report.changeTargets += isStable(ChordScaleSelector::classOf(classes, nearest->pitch)) ? 1 : 0;
    }
}

double entropyOf(const MetricNote* notes, std::size_t count, const MetricWindow& window) noexcept
{
    std::array<int, ImprovMetrics::kMaxBarTicks> bins{};
    const double barBeats = window.meter.beatsPerBar();
    const int binCount = std::clamp(tickOf(barBeats), 1, ImprovMetrics::kMaxBarTicks);
    for (std::size_t index = 0; index < count; ++index)
    {
        const double within = notes[index].ppq - std::floor(notes[index].ppq / barBeats) * barBeats;
        ++bins[static_cast<std::size_t>(std::clamp(tickOf(within), 0, binCount - 1))];
    }
    double entropy = 0.0;
    for (int bin = 0; bin < binCount; ++bin)
    {
        if (bins[static_cast<std::size_t>(bin)] == 0)
            continue;
        const double share = static_cast<double>(bins[static_cast<std::size_t>(bin)]) / static_cast<double>(count);
        entropy -= share * std::log2(share);
    }
    return entropy;
}

std::size_t roleIndex(NoteClass noteClass) noexcept
{
    return static_cast<std::size_t>(noteClass);
}

void recordFailure(ImprovReport& report, ImprovFailureRule rule, double ppq, int phraseIndex, int chordIndex,
                   int chordCycle, int pitch, NoteClass role, double scoreContribution) noexcept;

bool validNotes(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                ImprovReport& report) noexcept
{
    bool valid = true;
    for (std::size_t index = 0; index < count; ++index)
    {
        const MetricNote& note = notes[index];
        const bool invalidValue = !std::isfinite(note.ppq) || !std::isfinite(note.length) || note.length <= 0.0 ||
                                  note.pitch < 0 || note.pitch > 127;
        const bool outOfOrder = index > 0 && note.ppq < notes[index - 1].ppq;
        if (!invalidValue && !outOfOrder)
            continue;

        ++report.timingErrors;
        valid = false;
        const ChordSpan span = std::isfinite(note.ppq) ? ProgressionTimeline::at(source.progression, note.ppq)
                                                       : ChordSpan{};
        recordFailure(report, ImprovFailureRule::InvalidTiming, note.ppq, note.phrase, span.index,
                      static_cast<int>(span.cycle), note.pitch, NoteClass::Chromatic, 1.0);
    }
    return valid;
}

void recordFailure(ImprovReport& report, ImprovFailureRule rule, double ppq, int phraseIndex, int chordIndex,
                   int chordCycle, int pitch, NoteClass role, double scoreContribution) noexcept
{
    const double safePpq = std::isfinite(ppq) ? ppq : 0.0;
    if (report.firstFailure.valid && safePpq >= report.firstFailure.ppq)
        return;
    report.firstFailure = ImprovFailureTrace{rule, safePpq, phraseIndex, chordIndex, chordCycle, pitch, role,
                                             scoreContribution, true};
}

ImprovMetricSlice* phraseSlice(ImprovReport& report, int phraseIndex) noexcept
{
    for (std::size_t index = 0; index < report.phraseReportCount; ++index)
        if (report.phraseReports[index].phraseIndex == phraseIndex)
            return &report.phraseReports[index];
    return nullptr;
}

ImprovMetricSlice* chordSlice(ImprovReport& report, const ChordSpan& span, const MetricWindow& window) noexcept
{
    for (std::size_t index = 0; index < report.chordReportCount; ++index)
    {
        auto& current = report.chordReports[index];
        if (current.chordIndex == span.index && current.chordCycle == span.cycle)
            return &current;
    }

    if (report.chordReportCount == report.chordReports.size())
    {
        report.slicesTruncated = true;
        return nullptr;
    }

    auto& result = report.chordReports[report.chordReportCount++];
    result.chordIndex = span.index;
    result.chordCycle = static_cast<int>(span.cycle);
    result.startPpq = std::max(span.start, window.startPpq);
    result.endPpq = std::min(span.end, window.endPpq);
    return &result;
}

void initializeChordSlices(const AnalyzedProgression& source, const MetricWindow& window,
                           ImprovReport& report) noexcept
{
    double cursor = window.startPpq;
    while (cursor < window.endPpq - kEpsilon)
    {
        const ChordSpan span = ProgressionTimeline::at(source.progression, cursor);
        if (span.index < 0 || span.end <= cursor)
            return;
        chordSlice(report, span, window);
        cursor = std::min(span.end, window.endPpq);
    }
}

void addDurationRole(ImprovReport& report, ImprovMetricSlice* phrase, ImprovMetricSlice* chord, NoteClass role,
                     double duration) noexcept
{
    if (duration <= 0.0)
        return;
    const std::size_t index = roleIndex(role);
    report.durationRoleBeats[index] += duration;
    report.soundingDurationBeats += duration;
    if (phrase != nullptr)
    {
        phrase->durationRoleBeats[index] += duration;
        phrase->soundingBeats += duration;
    }
    if (chord != nullptr)
    {
        chord->durationRoleBeats[index] += duration;
        chord->soundingBeats += duration;
    }
    if (isStable(role))
    {
        report.stableDurationBeats += duration;
        if (phrase != nullptr)
            phrase->stableDurationBeats += duration;
        if (chord != nullptr)
            chord->stableDurationBeats += duration;
    }
}

void countOnsetsAndDurations(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                             const MetricWindow& window, ImprovReport& report) noexcept
{
    initializeChordSlices(source, window, report);
    double metricalStrength = 0.0;
    for (std::size_t index = 0; index < count; ++index)
    {
        const MetricNote& note = notes[index];
        if (note.ppq < window.startPpq || note.ppq >= window.endPpq)
        {
            ++report.outOfWindowNotes;
            continue;
        }

        ++report.windowNotes;
        const ChordSpan onsetSpan = ProgressionTimeline::at(source.progression, note.ppq);
        const PitchClassClasses onsetClasses = classesAt(source, note.ppq, window.blueNotes);
        const NoteClass onsetRole = ChordScaleSelector::classOf(onsetClasses, note.pitch);
        const std::size_t onsetRolePosition = roleIndex(onsetRole);
        ++report.onsetRoleCounts[onsetRolePosition];
        ImprovMetricSlice* onsetChord = chordSlice(report, onsetSpan, window);
        ImprovMetricSlice* onsetPhrase = phraseSlice(report, note.phrase);
        if (onsetChord != nullptr)
        {
            ++onsetChord->notes;
            ++onsetChord->onsetRoleCounts[onsetRolePosition];
            onsetChord->registerLow = std::min(onsetChord->registerLow, note.pitch);
            onsetChord->registerHigh = std::max(onsetChord->registerHigh, note.pitch);
        }
        if (onsetPhrase != nullptr)
        {
            ++onsetPhrase->notes;
            ++onsetPhrase->onsetRoleCounts[onsetRolePosition];
            onsetPhrase->registerLow = std::min(onsetPhrase->registerLow, note.pitch);
            onsetPhrase->registerHigh = std::max(onsetPhrase->registerHigh, note.pitch);
        }
        if (isStable(onsetRole))
        {
            if (onsetChord != nullptr)
                ++onsetChord->stableNotes;
            if (onsetPhrase != nullptr)
                ++onsetPhrase->stableNotes;
        }

        const double strength = window.meter.metricWeight(note.ppq);
        metricalStrength += strength;
        if (onsetChord != nullptr)
            onsetChord->metricalStrengthSum += strength;
        if (onsetPhrase != nullptr)
            onsetPhrase->metricalStrengthSum += strength;
        if (note.pitch < window.low || note.pitch > window.high)
        {
            const int distance = note.pitch < window.low ? window.low - note.pitch : note.pitch - window.high;
            ++report.wrongNotes;
            recordFailure(report, ImprovFailureRule::OutOfRange, note.ppq, note.phrase, onsetSpan.index,
                          static_cast<int>(onsetSpan.cycle), note.pitch, onsetRole, distance);
        }
        if (onsetRole == NoteClass::Avoid && strength >= ImprovMetrics::kStrongWeight - kEpsilon)
        {
            ++report.wrongNotes;
            recordFailure(report, ImprovFailureRule::AvoidOnStrongBeat, note.ppq, note.phrase, onsetSpan.index,
                          static_cast<int>(onsetSpan.cycle), note.pitch, onsetRole, strength);
        }

        if (onsetSpan.index >= 0 && onsetSpan.index < static_cast<int>(source.analysis.chordCount))
        {
            const auto keyMask = keyScaleMask(source.analysis.keys[static_cast<std::size_t>(onsetSpan.index)]);
            const auto pitchBit = static_cast<std::uint16_t>(1u << pitchClassOf(note.pitch));
            if ((keyMask & pitchBit) == 0 && !isStable(onsetRole))
                ++report.keyDriftNotes;
        }

        if (onsetRole == NoteClass::Chromatic && !note.finalNote)
        {
            const bool nextInPhrase = index + 1 < count && notes[index + 1].phrase == note.phrase;
            const int interval = nextInPhrase ? std::abs(notes[index + 1].pitch - note.pitch) : 0;
            if (nextInPhrase && interval == 1)
            {
                ++report.resolvedChromatic;
                if (onsetPhrase != nullptr)
                    ++onsetPhrase->resolvedChromatic;
                if (onsetChord != nullptr)
                    ++onsetChord->resolvedChromatic;
            }
            else
            {
                ++report.wrongNotes;
                if (onsetPhrase != nullptr)
                    ++onsetPhrase->unresolvedChromatic;
                if (onsetChord != nullptr)
                    ++onsetChord->unresolvedChromatic;
                recordFailure(report, ImprovFailureRule::UnresolvedChromatic, note.ppq, note.phrase,
                              onsetSpan.index, static_cast<int>(onsetSpan.cycle), note.pitch, onsetRole, 1.0);
            }
        }

        double cursor = std::max(note.ppq, window.startPpq);
        const double noteEnd = std::min(note.ppq + note.length, window.endPpq);
        while (cursor < noteEnd - kEpsilon)
        {
            const ChordSpan span = ProgressionTimeline::at(source.progression, cursor);
            if (span.index < 0 || span.end <= cursor)
                break;
            const double segmentEnd = std::min(noteEnd, span.end);
            const double duration = segmentEnd - cursor;
            const NoteClass role = ChordScaleSelector::classOf(classesAt(source, cursor, window.blueNotes), note.pitch);
            addDurationRole(report, onsetPhrase, chordSlice(report, span, window), role, duration);
            cursor = segmentEnd;
        }
    }
    report.meanMetricalStrength =
        report.windowNotes > 0 ? metricalStrength / static_cast<double>(report.windowNotes) : 0.0;
    report.harmonicCompatibility = report.soundingDurationBeats > 0.0
                                       ? report.stableDurationBeats / report.soundingDurationBeats
                                       : 0.0;
}

void countChordTargets(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                       const MetricWindow& window, ImprovReport& report) noexcept
{
    for (std::size_t chordIndex = 0; chordIndex < report.chordReportCount; ++chordIndex)
    {
        auto& slice = report.chordReports[chordIndex];
        if (slice.startPpq <= window.startPpq + kEpsilon)
            continue;
        ++report.harmonicTargetOpportunities;
        ++slice.targetOpportunities;

        const MetricNote* nearest = nullptr;
        for (std::size_t noteIndex = 0; noteIndex < count; ++noteIndex)
        {
            const double distance = std::abs(notes[noteIndex].ppq - slice.startPpq);
            if (notes[noteIndex].ppq >= window.startPpq && notes[noteIndex].ppq < window.endPpq &&
                distance < ImprovMetrics::kChangeWindowBeats - kEpsilon &&
                (nearest == nullptr || distance < std::abs(nearest->ppq - slice.startPpq)))
                nearest = &notes[noteIndex];
        }

        const NoteClass role = nearest == nullptr
                                   ? NoteClass::Chromatic
                                   : ChordScaleSelector::classOf(classesAt(source, slice.startPpq, window.blueNotes),
                                                                 nearest->pitch);
        if (nearest != nullptr && isStable(role))
        {
            ++report.harmonicTargetHits;
            ++slice.targetHits;
            continue;
        }

        ++report.harmonicTargetMisses;
        const int pitch = nearest == nullptr ? -1 : nearest->pitch;
        const int phraseIndex = nearest == nullptr ? -1 : nearest->phrase;
        recordFailure(report, ImprovFailureRule::MissedChordChangeTarget, slice.startPpq, phraseIndex,
                      slice.chordIndex, slice.chordCycle, pitch, role, 1.0);
    }
}

void updateSliceSummaries(ImprovReport& report, const MetricWindow& window) noexcept
{
    const double beatsPerBar = window.meter.beatsPerBar();
    for (std::size_t index = 0; index < report.phraseReportCount; ++index)
    {
        auto& slice = report.phraseReports[index];
        const double duration = slice.endPpq - slice.startPpq;
        if (duration <= 0.0)
            continue;
        slice.noteDensity = static_cast<double>(slice.notes) / (duration / beatsPerBar);
        slice.silenceRatio = std::clamp(1.0 - slice.soundingBeats / duration, 0.0, 1.0);
    }
    for (std::size_t index = 0; index < report.chordReportCount; ++index)
    {
        auto& slice = report.chordReports[index];
        const double duration = slice.endPpq - slice.startPpq;
        if (duration <= 0.0)
            continue;
        slice.noteDensity = static_cast<double>(slice.notes) / (duration / beatsPerBar);
        slice.silenceRatio = std::clamp(1.0 - slice.soundingBeats / duration, 0.0, 1.0);
    }
}
}

double ImprovMetrics::rhythmicSimilarity(const int* firstTicks, std::size_t firstCount, const int* secondTicks,
                                         std::size_t secondCount) noexcept
{
    std::size_t shared = 0;
    for (std::size_t index = 0; index < firstCount; ++index)
    {
        const bool repeated = std::find(firstTicks, firstTicks + index, firstTicks[index]) != firstTicks + index;
        if (!repeated && contains(secondTicks, secondCount, firstTicks[index]))
            ++shared;
    }

    std::size_t uniqueFirst = 0;
    for (std::size_t index = 0; index < firstCount; ++index)
        uniqueFirst += std::find(firstTicks, firstTicks + index, firstTicks[index]) == firstTicks + index ? 1 : 0;
    std::size_t uniqueSecond = 0;
    for (std::size_t index = 0; index < secondCount; ++index)
        uniqueSecond += std::find(secondTicks, secondTicks + index, secondTicks[index]) == secondTicks + index ? 1 : 0;

    const std::size_t total = uniqueFirst + uniqueSecond - shared;
    return total == 0 ? 1.0 : static_cast<double>(shared) / static_cast<double>(total);
}

double ImprovMetrics::contourSimilarity(const int* firstPitches, std::size_t firstCount, const int* secondPitches,
                                        std::size_t secondCount) noexcept
{
    const std::size_t shorter = std::min(firstCount, secondCount);
    if (shorter < 2)
        return 0.0;

    std::size_t identical = 0;
    for (std::size_t index = 1; index < shorter; ++index)
        identical += signOf(firstPitches[index] - firstPitches[index - 1]) ==
                             signOf(secondPitches[index] - secondPitches[index - 1])
                         ? 1
                         : 0;
    return static_cast<double>(identical) / static_cast<double>(shorter - 1);
}

const char* ImprovMetrics::noteClassName(NoteClass noteClass) noexcept
{
    switch (noteClass)
    {
    case NoteClass::ChordTone:
        return "chord-tone";
    case NoteClass::GuideTone:
        return "guide-tone";
    case NoteClass::Tension:
        return "tension";
    case NoteClass::Avoid:
        return "avoid";
    case NoteClass::Passing:
        return "passing";
    case NoteClass::Blue:
        return "blue";
    case NoteClass::Chromatic:
        return "chromatic";
    }
    return "unknown";
}

const char* ImprovMetrics::failureRuleName(ImprovFailureRule rule) noexcept
{
    switch (rule)
    {
    case ImprovFailureRule::None:
        return "none";
    case ImprovFailureRule::InvalidTiming:
        return "invalid-timing";
    case ImprovFailureRule::OutOfRange:
        return "out-of-range";
    case ImprovFailureRule::AvoidOnStrongBeat:
        return "avoid-on-strong-beat";
    case ImprovFailureRule::UnresolvedChromatic:
        return "unresolved-chromatic";
    case ImprovFailureRule::MissedChordChangeTarget:
        return "missed-chord-change-target";
    case ImprovFailureRule::UnstablePhraseEnding:
        return "unstable-phrase-ending";
    }
    return "unknown";
}

ImprovReport ImprovMetrics::analyse(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                                    const MetricWindow& window) noexcept
{
    ImprovReport report;
    report.notes = static_cast<int>(count);
    const double windowBeats = window.endPpq - window.startPpq;
    if (source.progression.slots.size() == 0 || !std::isfinite(windowBeats) || windowBeats <= 0.0 ||
        !std::isfinite(window.meter.beatsPerBar()) || window.meter.beatsPerBar() <= 0.0)
    {
        report.silenceRatio = 1.0;
        return report;
    }
    if (count > 0 && notes == nullptr)
    {
        report.timingErrors = 1;
        report.silenceRatio = 1.0;
        recordFailure(report, ImprovFailureRule::InvalidTiming, window.startPpq, -1, -1, -1, -1,
                      NoteClass::Chromatic, 0.0);
        return report;
    }
    if (!validNotes(notes, count, source, report))
    {
        report.silenceRatio = 1.0;
        return report;
    }

    countLines(notes, count, source, window, report);
    countChanges(notes, count, source, window, report);

    if (count > 0)
    {
        int lowest = notes[0].pitch;
        int highest = notes[0].pitch;
        for (std::size_t index = 0; index < count; ++index)
        {
            lowest = std::min(lowest, notes[index].pitch);
            highest = std::max(highest, notes[index].pitch);
        }
        report.registerCoverage = highest - lowest;
    }
    report.rhythmicEntropy = entropyOf(notes, count, window);

    std::array<PhraseSpan, kMaxPhrases> phrases{};
    int phraseCount = 0;
    for (std::size_t index = 0; index < count; ++index)
    {
        const double end = notes[index].ppq + notes[index].length;
        if (index == 0 || notes[index].phrase != notes[index - 1].phrase)
        {
            if (phraseCount == kMaxPhrases)
            {
                report.slicesTruncated = true;
                break;
            }
            phrases[static_cast<std::size_t>(phraseCount++)] =
                PhraseSpan{index, index, notes[index].ppq, end, notes[index].phrase};
            continue;
        }
        PhraseSpan& current = phrases[static_cast<std::size_t>(phraseCount - 1)];
        current.last = index;
        current.end = std::max(current.end, end);
    }

    double covered = 0.0;
    double lengthSum = 0.0;
    int recurring = 0;
    std::array<int, kMaxPhraseTicks> ticks{};
    std::array<int, kMaxPhraseTicks> earlierTicks{};
    std::array<int, kMaxPhraseTicks> pitches{};
    std::array<int, kMaxPhraseTicks> earlierPitches{};
    for (int phrase = 0; phrase < phraseCount; ++phrase)
    {
        const PhraseSpan& span = phrases[static_cast<std::size_t>(phrase)];
        lengthSum += span.end - span.start;
        covered += std::max(0.0, std::min(span.end, window.endPpq) - std::max(span.start, window.startPpq));

        const int tickCount = phraseTicks(notes, span, ticks.data());
        const int pitchCount = phrasePitches(notes, span, pitches.data());
        bool rhythmicRepeat = false;
        bool repeatedMaterial = false;
        for (int earlier = 0; earlier < phrase; ++earlier)
        {
            const PhraseSpan& earlierSpan = phrases[static_cast<std::size_t>(earlier)];
            const int earlierTickCount = phraseTicks(notes, earlierSpan, earlierTicks.data());
            const int earlierPitchCount = phrasePitches(notes, earlierSpan, earlierPitches.data());
            const bool rhythmMatches =
                rhythmicSimilarity(ticks.data(), static_cast<std::size_t>(tickCount), earlierTicks.data(),
                                   static_cast<std::size_t>(earlierTickCount)) >= kRecurrenceSimilarity - kEpsilon;
            rhythmicRepeat = rhythmicRepeat || rhythmMatches;
            const bool contourMatches =
                contourSimilarity(pitches.data(), static_cast<std::size_t>(pitchCount), earlierPitches.data(),
                                  static_cast<std::size_t>(earlierPitchCount)) >= kRecurrenceSimilarity - kEpsilon;
            if (rhythmMatches && contourMatches)
            {
                repeatedMaterial = true;
                break;
            }
        }

        if (rhythmicRepeat)
            ++recurring;
        if (repeatedMaterial)
            ++report.repeatedPhrases;

        const double sliceStart = std::max(span.start, window.startPpq);
        const double sliceEnd = std::min(span.end, window.endPpq);
        ImprovMetricSlice* slice = nullptr;
        if (sliceEnd > sliceStart)
        {
            if (report.phraseReportCount == report.phraseReports.size())
                report.slicesTruncated = true;
            else
            {
                slice = &report.phraseReports[report.phraseReportCount++];
                slice->phraseIndex = span.id;
                slice->startPpq = sliceStart;
                slice->endPpq = sliceEnd;
                slice->repeatedMaterial = repeatedMaterial;
                MetricWindow phraseWindow = window;
                phraseWindow.startPpq = sliceStart;
                phraseWindow.endPpq = sliceEnd;
                slice->rhythmicEntropy = entropyOf(notes + span.first, span.last - span.first + 1, phraseWindow);
            }
        }

        if (span.end <= window.endPpq + kEpsilon && notes[span.last].ppq >= window.startPpq)
        {
            const MetricNote& ending = notes[span.last];
            const ChordSpan endingSpan = ProgressionTimeline::at(source.progression, ending.ppq);
            const NoteClass endingRole =
                ChordScaleSelector::classOf(classesAt(source, ending.ppq, window.blueNotes), ending.pitch);
            ++report.phraseEndings;
            if (slice != nullptr)
                ++slice->phraseEndings;
            if (isStable(endingRole))
            {
                ++report.stablePhraseEndings;
                if (slice != nullptr)
                    ++slice->stablePhraseEndings;
            }
            else
            {
                recordFailure(report, ImprovFailureRule::UnstablePhraseEnding, ending.ppq, ending.phrase,
                              endingSpan.index, static_cast<int>(endingSpan.cycle), ending.pitch, endingRole,
                              1.0);
            }
        }
    }
    report.phraseCount = phraseCount;
    report.meanPhraseBeats = phraseCount > 0 ? lengthSum / phraseCount : 0.0;
    report.motifRecurrence = phraseCount > 1 ? static_cast<double>(recurring) / (phraseCount - 1) : 0.0;
    report.interPhraseSilenceRatio = std::clamp(1.0 - covered / windowBeats, 0.0, 1.0);

    countOnsetsAndDurations(notes, count, source, window, report);
    countChordTargets(notes, count, source, window, report);
    updateSliceSummaries(report, window);
    report.onsetsPerBar =
        static_cast<double>(report.windowNotes) / (windowBeats / window.meter.beatsPerBar());
    report.silenceRatio = std::clamp(1.0 - report.soundingDurationBeats / windowBeats, 0.0, 1.0);
    return report;
}
}
