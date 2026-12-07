#include "Core/Improv/HarmonicContext.h"

#include <cmath>
#include <limits>

#include "Core/Improv/PhrasePlanner.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SongPlan.h"
#include "Core/Theory/ApprovedTensions.h"
#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr double kCycleLowerInclusive = -9223372036854775808.0;
constexpr double kCycleUpperExclusive = 9223372036854775808.0;
constexpr double kBoundaryTolerance = 1.0e-6;
constexpr int kFifthDown = 7;

Key keyOf(SongKey key) noexcept
{
    return Key{key.root, key.mode == SongMode::Minor || key.mode == SongMode::Dorian};
}

bool validChordSpan(const SongPlan& plan, double ppq, ChordSpan& span, bool& held) noexcept
{
    if (!std::isfinite(ppq) || plan.chords.size() == 0 || plan.totalBars == 0)
        return false;

    const double songLength = plan.meter.barStart(plan.totalBars);
    if (!std::isfinite(songLength) || songLength <= 0.0)
        return false;

    double localPpq = ppq;
    std::int64_t cycle = 0;
    held = false;
    if (plan.end == SongEnd::Loop)
    {
        const double cycleValue = std::floor(ppq / songLength);
        if (cycleValue < kCycleLowerInclusive || cycleValue >= kCycleUpperExclusive)
            return false;
        cycle = static_cast<std::int64_t>(cycleValue);
        localPpq = ppq - cycleValue * songLength;
        if (localPpq < 0.0)
        {
            if (cycle == std::numeric_limits<std::int64_t>::min())
                return false;
            localPpq += songLength;
            --cycle;
        }
        else if (localPpq >= songLength)
        {
            localPpq -= songLength;
            ++cycle;
        }
    }
    else if (ppq < 0.0)
    {
        return false;
    }
    else if (ppq >= songLength)
    {
        if (plan.end != SongEnd::HoldLastChord)
            return false;
        const std::size_t last = plan.chords.size() - 1;
        const double lastStart = SongConductor::chordStartBeat(plan, last);
        span = ChordSpan{static_cast<int>(last), lastStart, std::numeric_limits<double>::max(), 0};
        held = true;
        return true;
    }

    std::size_t low = 0;
    std::size_t high = plan.chords.size();
    while (low < high)
    {
        const std::size_t middle = low + (high - low) / 2;
        if (SongConductor::chordStartBeat(plan, middle) <= localPpq + kBoundaryTolerance)
            low = middle + 1;
        else
            high = middle;
    }
    const std::size_t index = low == 0 ? 0 : low - 1;
    const double localStart = SongConductor::chordStartBeat(plan, index);
    const double localEnd = localStart + static_cast<double>(plan.chords[index].lengthInBeats);
    if (!std::isfinite(localStart) || !std::isfinite(localEnd) || localEnd <= localStart)
        return false;

    span.index = static_cast<int>(index);
    const double cycleOffset = static_cast<double>(cycle) * songLength;
    span.start = cycleOffset + localStart;
    span.end = cycleOffset + localEnd;
    span.cycle = cycle;
    return true;
}

int adjacentIndex(int index, int count, int direction) noexcept
{
    if (count <= 0)
        return -1;
    const int next = index + direction;
    if (next < 0)
        return count - 1;
    if (next >= count)
        return 0;
    return next;
}

bool cadenceTransition(ChordTransition transition) noexcept
{
    return transition == ChordTransition::DominantResolution || transition == ChordTransition::Plagal ||
           transition == ChordTransition::Deceptive;
}

void addSimultaneousNotes(HarmonicContext& context, double ppq, const SoundingNote* notes,
                          std::size_t count) noexcept
{
    if (notes == nullptr)
        return;
    for (std::size_t index = 0; index < count; ++index)
    {
        const SoundingNote& note = notes[index];
        if (note.pitch < 0 || note.pitch > 127 || note.length <= 0.0 || ppq < note.ppq ||
            ppq >= note.ppq + note.length)
            continue;
        context.simultaneousPitchClassMask |= static_cast<std::uint16_t>(1u << pitchClassOf(note.pitch));
    }
}

void completeContext(HarmonicContext& context, const Meter& meter, double ppq, const SoundingNote* notes,
                     std::size_t count) noexcept
{
    context.localMode = context.scale.scale;
    context.classes = ChordScaleSelector::classify(context.current, context.scale);
    context.chordToneMask = static_cast<std::uint16_t>(pitchClassMask(context.current) |
                                                       (1u << pitchClassOf(context.current.bass)));
    context.guideToneMask = ChordScaleSelector::guideToneMask(context.current);
    context.approvedTensionMask =
        transposeMask(approvedTensionIntervals(context.current.quality), context.current.root);
    std::uint16_t avoided = static_cast<std::uint16_t>(avoidMask(context.current) & ~context.approvedTensionMask);
    for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
        if (context.classes[static_cast<std::size_t>(pitchClass)] == NoteClass::Avoid)
            avoided |= static_cast<std::uint16_t>(1u << pitchClass);
    context.avoidedToneMask = static_cast<std::uint16_t>(avoided & ~context.chordToneMask);
    context.bassPitchClass = static_cast<std::uint8_t>(pitchClassOf(context.current.bass));
    context.metricalWeight = meter.metricWeight(ppq);
    context.repeatedHarmony =
        (context.hasPreviousChord && context.previous == context.current) ||
        (context.hasNextChord && context.next == context.current);
    context.pedalPoint = context.hasPreviousChord && context.hasNextChord &&
                         context.previous.bass == context.current.bass &&
                         context.next.bass == context.current.bass &&
                         (context.previous.root != context.current.root || context.next.root != context.current.root);
    context.vamp = context.hasPreviousChord && context.hasNextChord && context.previous == context.next &&
                   context.previous != context.current;
    addSimultaneousNotes(context, ppq, notes, count);
}

bool buildProgressionContext(const AnalyzedProgression& source, const ChordSpan& span, bool blueNotes,
                             const Meter& meter, double ppq, const SoundingNote* soundingNotes,
                             std::size_t soundingCount, HarmonicContext& context) noexcept
{
    const std::size_t count = source.progression.slots.size();
    if (span.index < 0 || static_cast<std::size_t>(span.index) >= count ||
        static_cast<std::size_t>(span.index) >= source.analysis.chordCount)
        return false;

    const int index = span.index;
    const ChordSlot& slot = source.progression.slots[static_cast<std::size_t>(index)];
    context.current = slot.chord;
    context.chordIndex = index;
    context.cycle = span.cycle;
    context.chordStartPpq = span.start;
    context.chordEndPpq = span.end;
    context.scaleOverride = slot.scale;
    context.allowedLimit = source.allowedLimit;
    context.key = source.analysis.keys[static_cast<std::size_t>(index)];
    context.keyConfidence = source.analysis.keyConfidence[static_cast<std::size_t>(index)];
    context.function = source.analysis.functions[static_cast<std::size_t>(index)];
    context.songMode = context.key.minor ? SongMode::Minor : SongMode::Major;

    const int previousIndex = adjacentIndex(index, static_cast<int>(count), -1);
    const int nextIndex = adjacentIndex(index, static_cast<int>(count), 1);
    if (previousIndex >= 0)
    {
        context.previous = source.progression.slots[static_cast<std::size_t>(previousIndex)].chord;
        context.previousKey = source.analysis.keys[static_cast<std::size_t>(previousIndex)];
        context.previousChordIndex = previousIndex;
        context.hasPreviousChord = true;
    }
    if (nextIndex >= 0)
    {
        context.next = source.progression.slots[static_cast<std::size_t>(nextIndex)].chord;
        context.nextKey = source.analysis.keys[static_cast<std::size_t>(nextIndex)];
        context.nextChordIndex = nextIndex;
        context.hasNextChord = true;
    }

    if (context.function.resolvesTo >= 0 &&
        static_cast<std::size_t>(context.function.resolvesTo) < count)
    {
        context.resolutionChordIndex = context.function.resolvesTo;
        context.resolution = source.progression.slots[static_cast<std::size_t>(context.resolutionChordIndex)].chord;
        context.hasResolution = true;
    }
    context.cadenceApproach = context.hasResolution;
    context.cadenceArrival = context.hasPreviousChord &&
                             source.analysis.functions[static_cast<std::size_t>(previousIndex)].resolvesTo == index;
    context.modulation = context.hasPreviousChord && context.previousKey != context.key;
    ChordScale scale = ChordScaleSelector::select(slot, context.function, context.key,
                                                   context.hasResolution ? &context.resolution : nullptr);
    if (blueNotes && (isDominantType(context.current.quality) || isMinorType(context.current.quality)))
        scale.blueNotes = true;
    context.scale = scale;
    completeContext(context, meter, ppq, soundingNotes, soundingCount);
    return true;
}

bool buildSongContext(const SongPlan& plan, const ChordSpan& span, bool held, ImprovStyle style,
                      bool blueNotes, std::uint16_t allowedLimit, const Meter& fallbackMeter, double ppq,
                      const SoundingNote* soundingNotes,
                      std::size_t soundingCount, HarmonicContext& context) noexcept
{
    if (span.index < 0 || static_cast<std::size_t>(span.index) >= plan.chords.size())
        return false;

    const std::size_t index = static_cast<std::size_t>(span.index);
    const SongChord& chord = plan.chords[index];
    const Key key = keyOf(chord.key);
    context.current = chord.chord;
    context.chordIndex = span.index;
    context.cycle = span.cycle;
    context.chordStartPpq = span.start;
    context.chordEndPpq = span.end;
    context.scaleOverride = chord.scale;
    context.key = key;
    context.songMode = chord.key.mode;
    context.function = chord.function;
    context.allowedLimit = allowedLimit;

    const bool looping = plan.end == SongEnd::Loop;
    const int previousIndex = index > 0 ? static_cast<int>(index - 1)
                                        : (looping ? static_cast<int>(plan.chords.size() - 1) : -1);
    const int nextIndex = index + 1 < plan.chords.size() ? static_cast<int>(index + 1)
                                                         : (looping ? 0
                                                                    : ((held || plan.end == SongEnd::HoldLastChord)
                                                                           ? span.index
                                                                           : -1));
    if (previousIndex >= 0)
    {
        const SongChord& previous = plan.chords[static_cast<std::size_t>(previousIndex)];
        context.previous = previous.chord;
        context.previousKey = keyOf(previous.key);
        context.previousChordIndex = previousIndex;
        context.hasPreviousChord = true;
    }
    if (nextIndex >= 0)
    {
        const SongChord& next = plan.chords[static_cast<std::size_t>(nextIndex)];
        context.next = next.chord;
        context.nextKey = keyOf(next.key);
        context.nextChordIndex = nextIndex;
        context.hasNextChord = true;
    }

    context.function = ChordFunctionAnalyzer::describe(chord.chord, key,
                                                        context.hasNextChord ? &context.next : nullptr, plan.blues);
    if (context.hasNextChord)
    {
        const ChordTransition transition = plan.chords[static_cast<std::size_t>(nextIndex)].transition;
        if (cadenceTransition(transition) || context.function.secondaryDominant ||
            context.function.tritoneSubstitute || context.function.backdoorDominant ||
            (isDominantType(chord.chord.quality) &&
             pitchClassOf(chord.chord.root - context.next.root) == kFifthDown))
        {
            context.function.resolvesTo = static_cast<std::int16_t>(nextIndex);
            context.resolutionChordIndex = nextIndex;
            context.resolution = context.next;
            context.hasResolution = true;
        }
        context.cadenceApproach = context.hasResolution || cadenceTransition(transition);
    }
    context.cadenceArrival = cadenceTransition(chord.transition);
    context.modulation = context.hasPreviousChord &&
                         plan.chords[static_cast<std::size_t>(previousIndex)].key != chord.key;
    if (context.hasPreviousChord)
        context.previousKey = keyOf(plan.chords[static_cast<std::size_t>(previousIndex)].key);
    if (context.hasNextChord)
        context.nextKey = keyOf(plan.chords[static_cast<std::size_t>(nextIndex)].key);

    const ChordSlot slot{chord.chord, chord.lengthInBeats, chord.scale};
    context.scale = ChordScaleSelector::select(slot, context.function, key,
                                                context.hasResolution ? &context.resolution : nullptr);
    context.scale.blueNotes = blueNotes &&
                              (isDominantType(chord.chord.quality) || isMinorType(chord.chord.quality));
    if (style == ImprovStyle::Blues && plan.blues && chord.chord.quality == ChordQuality::Dominant7)
        context.scale.blueNotes = true;

    const Meter& meter = plan.totalBars > 0 ? plan.meter : fallbackMeter;
    if (!held && plan.totalBars > 0)
    {
        const double songLength = meter.barStart(plan.totalBars);
        const double localPpq =
            plan.end == SongEnd::Loop ? ppq - static_cast<double>(span.cycle) * songLength : ppq;
        const auto bar = meter.barIndex(localPpq);
        if (bar >= 0 && bar < plan.totalBars)
        {
            const BarContext barContext = SongConductor::contextFor(plan, static_cast<int>(bar));
            if (barContext.active)
            {
                context.hasSongSection = true;
                context.section = barContext.sectionType;
                context.sectionIndex = barContext.sectionIndex;
                context.barInSection = barContext.barInSection;
                context.barsInSection = barContext.barsInSection;
                const double position = meter.positionInBar(localPpq) / meter.beatsPerBar();
                context.sectionIntensity = static_cast<float>(
                    static_cast<double>(barContext.intensityStart) +
                    (static_cast<double>(barContext.intensityEnd) - barContext.intensityStart) * position);
                context.sectionCadence = barContext.transitionOut == TransitionKind::Cadence;
            }
        }
    }

    completeContext(context, meter, ppq, soundingNotes, soundingCount);
    return true;
}
}

ChordSpan HarmonicContextBuilder::spanAt(const AnalyzedProgression& source, const SongPlan* songPlan,
                                         double ppq) noexcept
{
    if (!std::isfinite(ppq))
        return {};
    if (songPlan != nullptr)
    {
        ChordSpan span;
        bool held = false;
        if (validChordSpan(*songPlan, ppq, span, held))
            return span;
        return {};
    }
    return ProgressionTimeline::at(source.progression, ppq);
}

bool HarmonicContextBuilder::build(const AnalyzedProgression& source, const SongPlan* songPlan, ImprovStyle style,
                                   bool blueNotes, const Meter& meter, double ppq,
                                   const SoundingNote* soundingNotes, std::size_t soundingCount,
                                   HarmonicContext& context) noexcept
{
    context = HarmonicContext{};
    const ChordSpan span = spanAt(source, songPlan, ppq);
    if (span.index < 0)
        return false;
    if (songPlan == nullptr)
        return buildProgressionContext(source, span, blueNotes, meter, ppq, soundingNotes, soundingCount,
                                       context);
    bool held = false;
    ChordSpan checkedSpan;
    if (!validChordSpan(*songPlan, ppq, checkedSpan, held))
        return false;
    return buildSongContext(*songPlan, checkedSpan, held, style, blueNotes, source.allowedLimit, meter, ppq,
                            soundingNotes, soundingCount, context);
}
}
