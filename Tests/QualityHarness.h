#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "Core/Improv/ImprovMetrics.h"
#include "Core/Improv/NoteAudit.h"
#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Theory/ChordParser.h"

namespace arpe::testing
{
inline constexpr int kPitchClasses = 12;
inline constexpr double kHarnessEpsilon = 1.0e-6;
inline constexpr double kArrivalWindowBeats = 1.0;
inline constexpr int kRunStepSemitones = 2;

enum class Gate : std::size_t
{
    StableStrong,
    ChordToneStrong,
    ChangeArrival,
    ChordToneArrival,
    PhraseEnding,
    CadenceEnding,
    RegisterSpan,
    LeapRecovery,
    MotifRecurrence,
    RhythmicEntropy,
    OnsetsPerBar,
    Silence,
    KeyDrift,
    RepeatedPhrases,
    TopPitchClass,
    LongestRun,
    Repairs,
    InsertedRests,
    ApproachResolution,
    Count
};

inline constexpr std::size_t kGateCount = static_cast<std::size_t>(Gate::Count);

inline constexpr std::array<const char*, kGateCount> kGateNames{
    "stable_strong",  "chord_tone_strong", "change_arrival",  "chord_tone_arrival", "phrase_ending",
    "cadence_ending", "register_span",     "leap_recovery",   "motif_recurrence",   "rhythmic_entropy",
    "onsets_per_bar", "silence",           "key_drift",       "repeated_phrases",   "top_pitch_class",
    "longest_run",    "repairs",           "inserted_rests",  "approach_resolution"};

struct Ratio
{
    double part = 0.0;
    double whole = 0.0;

    void add(double addedPart, double addedWhole) noexcept
    {
        part += addedPart;
        whole += addedWhole;
    }
};

struct QualityTotals
{
    std::array<Ratio, kGateCount> gates{};
    int cases = 0;
    int notes = 0;
    int wrongNotes = 0;
    int outOfRange = 0;
    std::string trace;

    Ratio& at(Gate gate) noexcept { return gates[static_cast<std::size_t>(gate)]; }

    bool measured(Gate gate) const noexcept { return gates[static_cast<std::size_t>(gate)].whole > 0.0; }

    double value(Gate gate) const noexcept
    {
        const auto& ratio = gates[static_cast<std::size_t>(gate)];
        return ratio.whole > 0.0 ? ratio.part / ratio.whole : 0.0;
    }

    void add(const QualityTotals& other) noexcept
    {
        for (std::size_t index = 0; index < kGateCount; ++index)
            gates[index].add(other.gates[index].part, other.gates[index].whole);
        cases += other.cases;
        notes += other.notes;
        wrongNotes += other.wrongNotes;
        outOfRange += other.outOfRange;
        if (trace.empty())
            trace = other.trace;
    }
};

struct RenderedLine
{
    std::vector<MetricNote> notes;
    int repairs = 0;
    int insertedRests = 0;
};

inline RenderedLine renderLine(const PhraseRequest& request, int bars)
{
    RenderedLine line;
    std::int64_t bar = 0;
    int phrase = 0;
    while (bar < bars)
    {
        const auto slot = PhrasePlanner::slotAt(request.settings, bar);
        PhrasePlan plan;
        PhrasePlanner::plan(request, slot, plan);
        line.repairs += plan.repairs;
        line.insertedRests += plan.restsInserted;
        for (const auto& note : plan.notes)
            line.notes.push_back({note.ppq, note.length, note.note, phrase, note.line, note.finalNote});
        ++phrase;
        bar = slot.nextStartBar;
    }
    const double end = request.settings.meter.barStart(bars);
    std::erase_if(line.notes, [end](const MetricNote& note) { return note.ppq >= end - kHarnessEpsilon; });
    return line;
}

inline PhraseRequest qualityRequest(const AnalyzedProgression& source, ImprovStyle style, std::uint64_t seed,
                                    const Meter& meter, ImprovSafety safety = ImprovSafety::Strict)
{
    PhraseRequest request;
    request.source = &source;
    request.style = styleProfile(style);
    ImprovSettings settings;
    settings.style = style;
    settings.seed = seed;
    settings.meter = meter;
    settings.safety = safety;
    request.settings = resolveStyleDefaults(settings, request.style);
    return request;
}

struct HeardChord
{
    double start = 0.0;
    double end = 0.0;
    std::size_t index = 0;
};

inline HeardChord heardChordAt(const Progression& progression, double ppq)
{
    double cycle = 0.0;
    for (const auto& slot : progression.slots)
        cycle += slot.lengthInBeats;
    double start = std::floor((ppq + kHarnessEpsilon) / cycle) * cycle;
    for (std::size_t index = 0; index < progression.slots.size(); ++index)
    {
        const double end = start + progression.slots[index].lengthInBeats;
        if (ppq < end - kHarnessEpsilon)
            return {start, end, index};
        start = end;
    }
    return {start, start, 0};
}

inline bool soundsChordTone(const Progression& progression, double ppq, int pitch)
{
    const auto& chord = progression.slots[heardChordAt(progression, ppq).index].chord;
    const auto& definition = definitionOf(chord.quality);
    const int pitchClass = pitch % kPitchClasses;
    if (pitchClass == chord.bass)
        return true;
    for (std::size_t tone = 0; tone < definition.toneCount; ++tone)
        if (pitchClass == (chord.root + definition.tones[tone]) % kPitchClasses)
            return true;
    return false;
}

inline void countArrivals(const std::vector<MetricNote>& notes, const Progression& progression, double endPpq,
                          QualityTotals& totals)
{
    std::size_t next = 0;
    for (double change = 0.0; change < endPpq - kHarnessEpsilon;
         change = heardChordAt(progression, change).end)
    {
        const auto chord = heardChordAt(progression, change);
        const double limit = std::min(chord.end, change + kArrivalWindowBeats);
        while (next < notes.size() && notes[next].ppq < change - kHarnessEpsilon)
            ++next;
        if (next >= notes.size() || notes[next].ppq >= limit - kHarnessEpsilon)
            continue;
        totals.at(Gate::ChordToneArrival)
            .add(soundsChordTone(progression, notes[next].ppq, notes[next].pitch) ? 1.0 : 0.0, 1.0);
    }
}

inline void countCadences(const std::vector<MetricNote>& notes, const Progression& progression, const Meter& meter,
                          const std::vector<int>& cadenceBars, QualityTotals& totals)
{
    double cycle = 0.0;
    for (const auto& slot : progression.slots)
        cycle += slot.lengthInBeats;
    const double endPpq = notes.empty() ? 0.0 : notes.back().ppq;
    for (double offset = 0.0; offset < endPpq; offset += cycle)
        for (const int cadenceBar : cadenceBars)
        {
            const double barStart = offset + meter.barStart(cadenceBar - 1);
            const double barEnd = offset + meter.barStart(cadenceBar);
            for (std::size_t index = 0; index < notes.size(); ++index)
            {
                const auto& note = notes[index];
                const bool endsPhrase = index + 1 == notes.size() || notes[index + 1].phrase != note.phrase;
                if (endsPhrase && note.ppq >= barStart && note.ppq < barEnd)
                    totals.at(Gate::CadenceEnding)
                        .add(soundsChordTone(progression, note.ppq, note.pitch) ? 1.0 : 0.0, 1.0);
            }
        }
}

inline void countApproaches(const std::vector<MetricNote>& notes, const PhraseRequest& request,
                            QualityTotals& totals)
{
    SafetyContext context;
    context.source = request.source;
    context.style = request.style.style;
    context.meter = request.settings.meter;
    const auto& progression = request.source->progression;
    for (std::size_t index = 0; index < notes.size(); ++index)
    {
        const auto& note = notes[index];
        const auto masks = context.masksAt(note.ppq);
        const auto bit = 1u << (note.pitch % kPitchClasses);
        if ((masks.allowed & bit) != 0 || (masks.chromatic & bit) == 0)
            continue;
        const bool resolved = index + 1 < notes.size() && notes[index + 1].phrase == note.phrase &&
                              std::abs(notes[index + 1].pitch - note.pitch) == 1 &&
                              notes[index + 1].ppq - note.ppq <= kArrivalWindowBeats + kHarnessEpsilon &&
                              soundsChordTone(progression, notes[index + 1].ppq, notes[index + 1].pitch);
        totals.at(Gate::ApproachResolution).add(resolved ? 1.0 : 0.0, 1.0);
    }
}

inline int longestScaleRun(const std::vector<MetricNote>& notes)
{
    int longest = notes.empty() ? 0 : 1;
    int run = 1;
    int direction = 0;
    for (std::size_t index = 1; index < notes.size(); ++index)
    {
        const int move = notes[index].pitch - notes[index - 1].pitch;
        const bool step = notes[index].phrase == notes[index - 1].phrase && move != 0 &&
                          std::abs(move) <= kRunStepSemitones;
        const int heading = move > 0 ? 1 : -1;
        run = !step ? 1 : heading == direction ? run + 1 : 2;
        direction = step ? heading : 0;
        longest = std::max(longest, run);
    }
    return longest;
}

inline std::string traceOf(const ImprovFailureTrace& failure, const Progression& progression, const Meter& meter)
{
    constexpr std::array<const char*, 7> kRoleNames{"chord tone", "guide tone", "tension", "avoid",
                                                    "passing",    "blue",       "chromatic"};
    if (!failure.valid)
        return {};
    const auto& chord = progression.slots[heardChordAt(progression, failure.ppq).index].chord;
    return "bar " + std::to_string(meter.barIndex(failure.ppq) + 1) + " beat " +
           std::to_string(meter.positionInBar(failure.ppq) + 1.0) + " chord " + ChordParser::formatChord(chord) +
           " pitch " + std::to_string(failure.pitch) + " role " +
           kRoleNames[static_cast<std::size_t>(failure.role)];
}

inline QualityTotals measureLine(const RenderedLine& line, const PhraseRequest& request, int bars,
                                 const std::vector<int>& cadenceBars = {})
{
    QualityTotals totals;
    const auto& settings = request.settings;
    const auto& progression = request.source->progression;
    const auto& notes = line.notes;

    MetricWindow window;
    window.endPpq = settings.meter.barStart(bars);
    window.low = settings.low;
    window.high = settings.high;
    window.meter = settings.meter;
    window.blueNotes = request.style.blueNotes;
    const auto report = ImprovMetrics::analyse(notes.data(), notes.size(), *request.source, window);

    totals.cases = 1;
    totals.trace = traceOf(report.firstFailure, progression, settings.meter);
    totals.notes = static_cast<int>(notes.size());
    std::array<int, kPitchClasses> pitchClasses{};
    for (const auto& note : notes)
    {
        totals.outOfRange += note.pitch < settings.low || note.pitch > settings.high ? 1 : 0;
        ++pitchClasses[static_cast<std::size_t>(note.pitch % kPitchClasses)];
        if (settings.meter.metricWeight(note.ppq) >= ImprovMetrics::kStrongWeight - kHarnessEpsilon)
            totals.at(Gate::ChordToneStrong)
                .add(soundsChordTone(progression, note.ppq, note.pitch) ? 1.0 : 0.0, 1.0);
    }

    std::vector<AuditNote> audited;
    audited.reserve(notes.size());
    for (const auto& note : notes)
        audited.push_back({note.ppq, note.length, note.pitch});
    AuditSettings audit;
    audit.style = settings.style;
    audit.level = settings.safety;
    audit.low = settings.low;
    audit.high = settings.high;
    audit.meter = settings.meter;
    const auto auditReport =
        NoteAudit::run(audited.data(), audited.size(), *request.source, nullptr, 0, audit);
    for (const int count : auditReport.wrongNotes)
        totals.wrongNotes += count;

    const double noteCount = static_cast<double>(notes.size());
    totals.at(Gate::StableStrong).add(report.strongChordTones, report.strongNotes);
    totals.at(Gate::ChangeArrival).add(report.changeTargets, report.chordChanges);
    totals.at(Gate::PhraseEnding).add(report.stablePhraseEndings, report.phraseEndings);
    totals.at(Gate::RegisterSpan).add(report.registerCoverage, 1.0);
    totals.at(Gate::LeapRecovery).add(report.recoveredLeaps, report.leaps);
    totals.at(Gate::MotifRecurrence).add(report.motifRecurrence, 1.0);
    totals.at(Gate::RhythmicEntropy).add(report.rhythmicEntropy, 1.0);
    totals.at(Gate::OnsetsPerBar).add(report.onsetsPerBar, 1.0);
    totals.at(Gate::Silence).add(report.silenceRatio, 1.0);
    totals.at(Gate::KeyDrift).add(report.keyDriftNotes, noteCount);
    totals.at(Gate::RepeatedPhrases).add(report.repeatedPhrases, report.phraseCount);
    totals.at(Gate::TopPitchClass).add(*std::max_element(pitchClasses.begin(), pitchClasses.end()), noteCount);
    totals.at(Gate::LongestRun).add(longestScaleRun(notes), 1.0);
    totals.at(Gate::Repairs).add(line.repairs, noteCount);
    totals.at(Gate::InsertedRests).add(line.insertedRests, noteCount);

    countApproaches(notes, request, totals);
    countArrivals(notes, progression, window.endPpq, totals);
    countCadences(notes, progression, settings.meter, cadenceBars, totals);
    return totals;
}
}
