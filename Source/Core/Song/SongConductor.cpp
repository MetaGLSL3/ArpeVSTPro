#include "Core/Song/SongConductor.h"

#include <algorithm>
#include <cmath>

#include "Core/Song/HarmonyPlanner.h"
#include "Core/Song/SectionProfile.h"

namespace arpe
{
namespace
{
constexpr double kBeatTolerance = 1.0e-6;

void assignDrumTransition(const TransitionSpec& spec, int sectionBars, BarContext& context) noexcept
{
    if (spec.drums == DrumTransition::None)
        return;
    const int barsLeft = sectionBars - context.barInSection;
    const int total = spec.spanBars >= 1 ? std::min(spec.spanBars, sectionBars) : 1;
    if (barsLeft > total)
        return;
    context.drumTransition = spec.drums;
    context.transitionBarsLeft = static_cast<std::uint8_t>(barsLeft);
    context.transitionBars = static_cast<std::uint8_t>(total);
    context.drumSpanBeats = static_cast<std::uint8_t>(spec.spanBars >= 1 ? 0 : spec.spanBeats);
}

void addChordChanges(const SongPlan& plan, BarContext& context, double barStart, double barEnd) noexcept
{
    for (std::size_t index = context.chordIndex; index < plan.chords.size(); ++index)
    {
        const double start = SongConductor::chordStartBeat(plan, index);
        if (start >= barEnd - kBeatTolerance)
            break;
        if (start < barStart - kBeatTolerance)
            continue;
        if (!context.chordChanges.push_back(
                {start - barStart, plan.chords[index].chord, static_cast<std::uint16_t>(index)}))
            break;
    }
}
}

int AttackMap::ticksPerBar(const Meter& meter) noexcept
{
    const auto ticks = static_cast<int>(std::lround(meter.beatsPerBar() * kTicksPerQuarter));
    return std::clamp(ticks, 0, kMaximumTicks);
}

int AttackMap::tickOf(double beatInBar) noexcept
{
    return static_cast<int>(std::lround(beatInBar * kTicksPerQuarter));
}

void AttackMap::reset(const Meter& meter) noexcept
{
    words.fill(0);
    ticks = ticksPerBar(meter);
}

void AttackMap::mark(double beatInBar) noexcept
{
    markTick(tickOf(beatInBar));
}

void AttackMap::markTick(int tick) noexcept
{
    if (tick < 0 || tick >= ticks)
        return;
    words[static_cast<std::size_t>(tick / kWordBits)] |= std::uint64_t{1} << (tick % kWordBits);
}

bool AttackMap::has(int tick) const noexcept
{
    if (tick < 0 || tick >= ticks)
        return false;
    return (words[static_cast<std::size_t>(tick / kWordBits)] >> (tick % kWordBits) & 1u) != 0;
}

int AttackMap::count() const noexcept
{
    int total = 0;
    for (int tick = 0; tick < ticks; ++tick)
        total += has(tick) ? 1 : 0;
    return total;
}

void SongConductor::index(SongPlan& plan) noexcept
{
    plan.sectionStarts.clear();
    int start = 0;
    for (const auto& section : plan.sections)
    {
        plan.sectionStarts.push_back(static_cast<std::uint16_t>(start));
        start += section.bars;
    }
    plan.sectionStarts.push_back(static_cast<std::uint16_t>(start));

    plan.barChords.clear();
    const double beatsPerBar = plan.meter.beatsPerBar();
    std::size_t chord = 0;
    for (int bar = 0; bar < plan.totalBars; ++bar)
    {
        const double barStart = bar * beatsPerBar;
        while (chord + 1 < plan.chords.size() && chordStartBeat(plan, chord + 1) <= barStart + kBeatTolerance)
            ++chord;
        plan.barChords.push_back(static_cast<std::uint16_t>(chord));
    }
}

std::size_t SongConductor::sectionAt(const SongPlan& plan, int bar, int& comparisons) noexcept
{
    std::size_t low = 0;
    std::size_t high = plan.sections.size();
    while (high - low > 1)
    {
        const std::size_t middle = low + (high - low) / 2;
        ++comparisons;
        if (plan.sectionStarts[middle] <= bar)
            low = middle;
        else
            high = middle;
    }
    return low;
}

double SongConductor::chordStartBeat(const SongPlan& plan, std::size_t chordIndex) noexcept
{
    const auto& chord = plan.chords[chordIndex];
    return chord.startBar * plan.meter.beatsPerBar() + static_cast<double>(chord.startBeat);
}

BarContext SongConductor::neutral(int bar) noexcept
{
    BarContext context;
    context.bar = bar;
    return context;
}

BarContext SongConductor::contextFor(const SongPlan& plan, int bar) noexcept
{
    int comparisons = 0;
    return contextFor(plan, bar, comparisons);
}

BarContext SongConductor::contextFor(const SongPlan& plan, int bar, int& comparisons) noexcept
{
    ++comparisons;
    const bool indexed = plan.sectionStarts.size() == plan.sections.size() + 1 &&
                         plan.barChords.size() == plan.totalBars && plan.chords.size() > 0;
    if (!indexed || bar < 0 || bar >= plan.totalBars)
        return neutral(bar);

    const std::size_t sectionIndex = sectionAt(plan, bar, comparisons);
    const auto& section = plan.sections[sectionIndex];
    const double beatsPerBar = plan.meter.beatsPerBar();
    const double barStart = bar * beatsPerBar;

    BarContext context;
    context.active = true;
    context.bar = bar;
    context.sectionType = section.type;
    context.sectionIndex = static_cast<std::uint8_t>(sectionIndex);
    context.barInSection = static_cast<std::uint16_t>(bar - plan.sectionStarts[sectionIndex]);
    context.barsInSection = section.bars;
    context.hasNextSection = sectionIndex + 1 < plan.sections.size();
    if (context.hasNextSection)
        context.nextSection = plan.sections[sectionIndex + 1].type;
    context.intensityStart = SectionProfile::intensityAt(plan, bar, 0.0, beatsPerBar);
    context.intensityEnd = SectionProfile::intensityAt(plan, bar, beatsPerBar, beatsPerBar);
    const bool lastBarOfSection = context.barInSection + 1 == section.bars;
    context.transitionOut = lastBarOfSection ? section.transitionOut : TransitionKind::None;
    assignDrumTransition(TransitionPlanner::specOf(plan, sectionIndex), section.bars, context);

    const std::size_t chordIndex = plan.barChords[static_cast<std::size_t>(bar)];
    const auto& chord = plan.chords[chordIndex];
    context.chordIndex = static_cast<std::uint16_t>(chordIndex);
    context.chord = chord.chord;
    context.nextChord = HarmonyPlanner::nextChord(plan, chordIndex);
    context.beatsUntilChange = chordStartBeat(plan, chordIndex) + static_cast<double>(chord.lengthInBeats) - barStart;
    context.transition =
        chordIndex + 1 < plan.chords.size() ? plan.chords[chordIndex + 1].transition : ChordTransition::Repeat;
    context.key = chord.key;
    context.isFirstBarOfSong = bar == 0;
    context.isLastBarOfSong = bar + 1 == plan.totalBars;
    addChordChanges(plan, context, barStart, barStart + beatsPerBar);
    return context;
}
}
