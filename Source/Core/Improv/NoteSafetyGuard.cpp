#include "Core/Improv/NoteSafetyGuard.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Core/Theory/ApprovedTensions.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr std::uint16_t kBlueIntervals = intervalMask({3, 6, 10});
constexpr std::uint16_t kSharpEleventh = intervalMask({6});

bool has(std::uint16_t mask, int pitchClass) noexcept
{
    return (mask >> pitchClassOf(pitchClass) & 1u) != 0;
}

bool lydianFamily(ScaleType scale) noexcept
{
    return scale == ScaleType::Lydian || scale == ScaleType::LydianDominant || scale == ScaleType::LydianAugmented;
}

bool bluesChord(ChordQuality quality) noexcept
{
    return quality == ChordQuality::Dominant7 || quality == ChordQuality::Minor7;
}

std::uint16_t avoidedClasses(const PitchClassClasses& classes) noexcept
{
    unsigned mask = 0;
    for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
        if (classes[static_cast<std::size_t>(pitchClass)] == NoteClass::Avoid)
            mask |= 1u << pitchClass;
    return static_cast<std::uint16_t>(mask);
}

struct Segment
{
    std::size_t slot;
    double start;
    double end;
};

template <typename Visit>
void forEachSegment(const Progression& progression, double start, double end, Visit&& visit) noexcept
{
    double position = start;
    for (std::size_t guard = 0; guard <= static_cast<std::size_t>(kMaxChords) + 1; ++guard)
    {
        const ChordSpan span = ProgressionTimeline::at(progression, position);
        if (span.index < 0)
            return;
        if (!visit(Segment{static_cast<std::size_t>(span.index), span.start, span.end}))
            return;
        if (span.end >= end - NoteSafetyGuard::kEpsilon || span.end <= position)
            return;
        position = span.end;
    }
}

double endOf(const PlannedNote& note) noexcept
{
    return note.ppq + static_cast<double>(note.length);
}
}

SlotMasks NoteSafetyGuard::masksOf(const AnalyzedProgression& source, std::size_t slotIndex,
                                   ImprovStyle style) noexcept
{
    const ChordSlot& slot = source.progression.slots[slotIndex];
    const Chord& chord = slot.chord;
    const ChordFunction& function = source.analysis.functions[slotIndex];
    const Chord* target = function.resolvesTo >= 0
                              ? &source.progression.slots[static_cast<std::size_t>(function.resolvesTo)].chord
                              : nullptr;
    ChordScale scale = ChordScaleSelector::select(slot, function, source.analysis.keys[slotIndex], target);
    scale.blueNotes = false;
    const PitchClassClasses classes = ChordScaleSelector::classify(chord, scale);

    SlotMasks masks;
    masks.chordTones = static_cast<std::uint16_t>(pitchClassMask(chord) | (1u << pitchClassOf(chord.bass)));
    const std::uint16_t approved = transposeMask(approvedTensionIntervals(chord.quality), chord.root);
    const auto definitionAvoid = static_cast<std::uint16_t>(avoidMask(chord) & ~approved);
    masks.avoided = static_cast<std::uint16_t>((definitionAvoid | avoidedClasses(classes)) & ~masks.chordTones);

    const bool overridden = slot.scale != kAutomaticScale;
    std::uint16_t alteredIntervals = kAlteredIntervals;
    if (lydianFamily(scale.scale))
        alteredIntervals = static_cast<std::uint16_t>(alteredIntervals & ~kSharpEleventh);
    const auto altered = overridden ? std::uint16_t{0}
                                    : static_cast<std::uint16_t>(transposeMask(alteredIntervals, chord.root) &
                                                                 ~(masks.chordTones | approved));
    const auto scaleTones = static_cast<std::uint16_t>(scale.mask & ~masks.avoided & ~altered);
    auto allowed = static_cast<std::uint16_t>(masks.chordTones | approved | scaleTones);
    if (style == ImprovStyle::Blues && bluesChord(chord.quality))
        allowed = static_cast<std::uint16_t>(allowed | transposeMask(kBlueIntervals, chord.root));
    masks.allowed = static_cast<std::uint16_t>((allowed & ~masks.avoided) | masks.chordTones);
    masks.allowed = static_cast<std::uint16_t>(masks.allowed & source.allowedLimit);
    masks.chromatic = static_cast<std::uint16_t>(kFullPitchClassMask & ~masks.allowed & ~masks.avoided);
    return masks;
}

bool NoteSafetyGuard::resolvesChromatic(const SafetyContext& context, const PlannedNote* notes, std::size_t count,
                                        std::size_t index) noexcept
{
    const PlannedNote& note = notes[index];
    if (index + 1 >= count || static_cast<double>(note.length) > kChromaticMaximumBeats + kEpsilon)
        return false;
    if (context.meter.metricWeight(note.ppq) >= Meter::kBeatWeight - kEpsilon)
        return false;
    const PlannedNote& next = notes[index + 1];
    if (next.ppq - note.ppq > kResolveWindowBeats + kEpsilon || std::abs(static_cast<int>(next.note) - note.note) != 1)
        return false;
    const ChordSpan span = ProgressionTimeline::at(context.source->progression, next.ppq);
    if (span.index < 0)
        return false;
    const SlotMasks& masks = context.masks(static_cast<std::size_t>(span.index));
    return has(masks.chordTones, next.note);
}

const SlotMasks& SafetyContext::masks(std::size_t slot) const noexcept
{
    if (!ready[slot])
    {
        cache[slot] = NoteSafetyGuard::masksOf(*source, slot, style);
        ready[slot] = true;
    }
    return cache[slot];
}

WrongNote NoteSafetyGuard::classify(const SafetyContext& context, const PlannedNote* notes, std::size_t count,
                                    std::size_t index) noexcept
{
    const PlannedNote& note = notes[index];
    if (note.note < context.low || note.note > context.high)
        return WrongNote::OutOfRange;
    WrongNote result = WrongNote::None;
    bool first = true;
    forEachSegment(context.source->progression, note.ppq, endOf(note), [&](const Segment& segment) {
        const SlotMasks& masks = context.masks(segment.slot);
        const bool allowed = has(masks.allowed, note.note);
        bool accepted = allowed;
        if (!allowed && first && context.safety == ImprovSafety::ResolvedChromatic && has(masks.chromatic, note.note))
            accepted = endOf(note) <= segment.end + kEpsilon && resolvesChromatic(context, notes, count, index);
        if (!accepted)
        {
            if (!first)
                result = WrongNote::AcrossChange;
            else if (has(masks.avoided, note.note))
                result = WrongNote::Avoid;
            else if (has(masks.chromatic, note.note))
                result = WrongNote::Chromatic;
            else
                result = WrongNote::OutsideChord;
            return false;
        }
        first = false;
        return true;
    });
    if (result == WrongNote::None && context.others != nullptr)
    {
        const int chordSlot = ProgressionTimeline::at(context.source->progression, note.ppq).index;
        const bool chordTone = chordSlot >= 0 && has(context.masks(static_cast<std::size_t>(chordSlot)).chordTones, note.note);
        if (!chordTone && ClashChecker::clashes(note.ppq, static_cast<double>(note.length), note.note, context.others,
                                                 context.otherCount))
            result = WrongNote::Clash;
    }
    return result;
}

namespace
{
int contourDirection(const PlannedNote* notes, std::size_t count, std::size_t index) noexcept
{
    if (index + 1 < count)
        return notes[index + 1].note >= notes[index].note ? 1 : -1;
    if (index > 0)
        return notes[index - 1].note >= notes[index].note ? 1 : -1;
    return 1;
}

bool shorten(const SafetyContext& context, PlannedNote* notes, std::size_t count, std::size_t index) noexcept
{
    PlannedNote& note = notes[index];
    double firstEnd = 0.0;
    bool found = false;
    forEachSegment(context.source->progression, note.ppq, endOf(note), [&](const Segment& segment) {
        firstEnd = segment.end;
        found = true;
        return false;
    });
    if (!found)
        return false;
    const SlotMasks& masks =
        context.masks(static_cast<std::size_t>(ProgressionTimeline::at(context.source->progression, note.ppq).index));
    if (!has(masks.allowed, note.note) || firstEnd - note.ppq < NoteSafetyGuard::kMinimumShortenedBeats)
        return false;
    const float previous = note.length;
    note.length = static_cast<float>(firstEnd - note.ppq);
    if (NoteSafetyGuard::classify(context, notes, count, index) == WrongNote::None)
        return true;
    note.length = previous;
    return false;
}

bool movePitch(const SafetyContext& context, PlannedNote* notes, std::size_t count, std::size_t index) noexcept
{
    PlannedNote& note = notes[index];
    const int original = note.note;
    const int direction = contourDirection(notes, count, index);
    const SlotMasks& first = context.masks(
        static_cast<std::size_t>(std::max(0, ProgressionTimeline::at(context.source->progression, note.ppq).index)));
    int best = -1;
    int bestRank = 0;
    for (int move = -NoteSafetyGuard::kMaximumRepairDistance; move <= NoteSafetyGuard::kMaximumRepairDistance; ++move)
    {
        const int pitch = original + move;
        if (move == 0 || pitch < context.low || pitch > context.high || pitch < 0 || pitch > 127)
            continue;
        note.note = static_cast<std::uint8_t>(pitch);
        if (NoteSafetyGuard::classify(context, notes, count, index) != WrongNote::None)
            continue;
        const int rank = (has(first.chordTones, pitch) ? 0 : 100) + std::abs(move) * 10 + (move * direction > 0 ? 0 : 1);
        if (best < 0 || rank < bestRank)
        {
            best = pitch;
            bestRank = rank;
        }
    }
    note.note = static_cast<std::uint8_t>(best >= 0 ? best : original);
    return best >= 0;
}
}

bool NoteSafetyGuard::moveToAllowed(const SafetyContext& context, PlannedNote& note) noexcept
{
    return movePitch(context, &note, 1, 0);
}

void NoteSafetyGuard::clipAtChange(const SafetyContext& context, PlannedNote& note) noexcept
{
    bool first = true;
    double clip = -1.0;
    forEachSegment(context.source->progression, note.ppq, endOf(note), [&](const Segment& segment) {
        if (first)
        {
            first = false;
            return true;
        }
        if (!has(context.masks(segment.slot).allowed, note.note))
            clip = segment.start;
        return clip < 0.0;
    });
    if (clip - note.ppq >= kMinimumShortenedBeats)
        note.length = static_cast<float>(clip - note.ppq);
}

SafetyStats NoteSafetyGuard::apply(const SafetyContext& context, PhrasePlan& plan) noexcept
{
    SafetyStats stats;
    if (context.safety == ImprovSafety::Free || context.source == nullptr)
        return stats;
    PlannedNote* notes = &plan.notes[0];
    for (int pass = 0; pass < kMaximumPasses; ++pass)
    {
        bool changed = false;
        std::array<bool, kMaxPhraseNotes> remove{};
        for (std::size_t index = 0; index < plan.notes.size(); ++index)
        {
            if (classify(context, notes, plan.notes.size(), index) == WrongNote::None)
                continue;
            changed = true;
            ++stats.repairs;
            if (shorten(context, notes, plan.notes.size(), index) ||
                movePitch(context, notes, plan.notes.size(), index))
                continue;
            remove[index] = true;
            ++stats.restsInserted;
            notes[index].length = 0.0f;
            notes[index].note = static_cast<std::uint8_t>(std::clamp(static_cast<int>(notes[index].note), 0, 127));
        }
        if (!changed)
            break;
        FixedVector<PlannedNote, kMaxPhraseNotes> kept;
        int climax = -1;
        for (std::size_t index = 0; index < plan.notes.size(); ++index)
        {
            if (remove[index])
                continue;
            if (static_cast<int>(index) == plan.climaxIndex)
                climax = static_cast<int>(kept.size());
            kept.push_back(plan.notes[index]);
        }
        plan.notes = kept;
        plan.climaxIndex = climax;
    }
    return stats;
}
}
