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
    ChordScale scale = ChordScaleSelector::select(source.progression.slots[index], function, source.analysis.keys[index], target);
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
};

int phraseTicks(const MetricNote* notes, const PhraseSpan& span, int* ticks) noexcept
{
    int count = 0;
    for (std::size_t index = span.first; index <= span.last && count < ImprovMetrics::kMaxPhraseTicks; ++index)
        ticks[count++] = tickOf(notes[index].ppq - notes[span.first].ppq);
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
        if (change < window.startPpq - kEpsilon)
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

ImprovReport ImprovMetrics::analyse(const MetricNote* notes, std::size_t count, const AnalyzedProgression& source,
                                    const MetricWindow& window) noexcept
{
    ImprovReport report;
    report.notes = static_cast<int>(count);
    const double windowBeats = window.endPpq - window.startPpq;
    if (count == 0 || source.progression.slots.size() == 0 || windowBeats <= 0.0)
    {
        report.silenceRatio = 1.0;
        return report;
    }

    countLines(notes, count, source, window, report);
    countChanges(notes, count, source, window, report);

    int lowest = notes[0].pitch;
    int highest = notes[0].pitch;
    for (std::size_t index = 0; index < count; ++index)
    {
        lowest = std::min(lowest, notes[index].pitch);
        highest = std::max(highest, notes[index].pitch);
    }
    report.registerCoverage = highest - lowest;
    report.onsetsPerBar = static_cast<double>(count) / (windowBeats / window.meter.beatsPerBar());
    report.rhythmicEntropy = entropyOf(notes, count, window);

    std::array<PhraseSpan, kMaxPhrases> phrases{};
    int phraseCount = 0;
    for (std::size_t index = 0; index < count; ++index)
    {
        const double end = notes[index].ppq + notes[index].length;
        if (index == 0 || notes[index].phrase != notes[index - 1].phrase)
        {
            if (phraseCount == kMaxPhrases)
                break;
            phrases[static_cast<std::size_t>(phraseCount++)] = PhraseSpan{index, index, notes[index].ppq, end};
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
    for (int phrase = 0; phrase < phraseCount; ++phrase)
    {
        const PhraseSpan& span = phrases[static_cast<std::size_t>(phrase)];
        lengthSum += span.end - span.start;
        covered += std::max(0.0, std::min(span.end, window.endPpq) - std::max(span.start, window.startPpq));

        const int tickCount = phraseTicks(notes, span, ticks.data());
        for (int earlier = 0; earlier < phrase; ++earlier)
        {
            const int earlierCount = phraseTicks(notes, phrases[static_cast<std::size_t>(earlier)], earlierTicks.data());
            if (rhythmicSimilarity(ticks.data(), static_cast<std::size_t>(tickCount), earlierTicks.data(),
                                   static_cast<std::size_t>(earlierCount)) >= kRecurrenceSimilarity - kEpsilon)
            {
                ++recurring;
                break;
            }
        }
    }
    report.phraseCount = phraseCount;
    report.meanPhraseBeats = phraseCount > 0 ? lengthSum / phraseCount : 0.0;
    report.motifRecurrence = phraseCount > 1 ? static_cast<double>(recurring) / (phraseCount - 1) : 0.0;
    report.silenceRatio = std::clamp(1.0 - covered / windowBeats, 0.0, 1.0);
    return report;
}
}
