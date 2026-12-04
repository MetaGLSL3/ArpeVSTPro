#include "Core/Improv/ExpressionStage.h"

#include <algorithm>
#include <cmath>

#include "Core/Performance/Grid.h"
#include "Core/Random.h"

namespace arpe
{
namespace
{
constexpr std::uint64_t kTimingStream = 0x54494d;
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr double kPickupBeats = 1.5;
constexpr int kRankNoteOff = 1;
constexpr int kRankReset = 2;
constexpr int kRankNoteOn = 3;
constexpr int kRankExpression = 4;
constexpr int kTicksPerBeatForKey = 12;
constexpr int kMaxSlotsPerRender = 16;
}

void ExpressionStage::reset() noexcept
{
    for (PhrasePlan& plan : plans)
        plan = PhrasePlan{};
    used.fill(false);
    nextSlot = 0;
    hasKey = false;
}

int ExpressionStage::bendValue(double semitones, int bendRange) noexcept
{
    const double perSemitone = static_cast<double>(kPitchBendCentre) / static_cast<double>(std::max(1, bendRange));
    return std::clamp(static_cast<int>(std::lround(kPitchBendCentre + semitones * perSemitone)), 0, kPitchBendMaximum);
}

double ExpressionStage::swungPpq(double ppq, double swing) noexcept
{
    const double delay = std::clamp(swing, 0.0, Grid::kMaximumSwing) * kOffbeat / kSwingDivisor;
    if (delay <= 0.0)
        return ppq;
    const double beat = std::floor(ppq);
    const double within = ppq - beat;
    const double swungOffbeat = kOffbeat + delay;
    if (within <= kOffbeat)
        return beat + within * swungOffbeat / kOffbeat;
    return beat + swungOffbeat + (within - kOffbeat) * (1.0 - swungOffbeat) / (1.0 - kOffbeat);
}

const PhrasePlan& ExpressionStage::planFor(const PhraseRequest& request, const PhraseSlot& slot) noexcept
{
    for (std::size_t index = 0; index < plans.size(); ++index)
        if (used[index] && plans[index].slot.index == slot.index)
            return plans[index];

    const auto target = static_cast<std::size_t>(nextSlot);
    nextSlot = (nextSlot + 1) % kCachedPlans;
    PhrasePlanner::plan(request, slot, plans[target]);
    used[target] = true;
    return plans[target];
}

void ExpressionStage::addNote(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                              std::int64_t blockStart, std::int64_t blockEnd, Events& output) const noexcept
{
    const ImprovSettings& settings = request.settings;
    const auto sampleOf = [&](double ppq) {
        return timing.anchorSample +
               static_cast<std::int64_t>(std::llround((swungPpq(ppq, settings.swing) - timing.anchorPpq) *
                                                      timing.samplesPerQuarter));
    };
    const auto samplesOf = [&](double milliseconds) {
        return static_cast<std::int64_t>(std::llround(milliseconds * timing.sampleRate / kMillisecondsPerSecond));
    };

    Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(std::llround(note.ppq * kTicksPerBeatForKey)),
                              kTimingStream)};
    const double humanMilliseconds =
        ExpressionShaper::humanizeMilliseconds(static_cast<double>(settings.humanize), random.nextFloat());
    const std::int64_t shift = samplesOf(static_cast<double>(settings.feelMilliseconds) + humanMilliseconds);

    const std::int64_t on = sampleOf(note.ppq) + shift;
    const std::int64_t off = std::max(sampleOf(note.ppq + static_cast<double>(note.length)) + shift, on + 1);

    FixedVector<ExpressionEvent, 24> events;
    const auto add = [&](std::int64_t sample, ExpressionEventKind kind, int data, int value, int rank) {
        events.push_back({sample, kind, static_cast<std::uint8_t>(data), value, static_cast<std::uint8_t>(rank)});
    };

    add(on, ExpressionEventKind::NoteOn, note.note, note.velocity, kRankNoteOn);
    add(off, ExpressionEventKind::NoteOff, note.note, 0, kRankNoteOff);

    if (settings.expression)
    {
        const bool isLong = static_cast<double>(note.length) >= kLongNoteBeats;
        const int range = settings.bendRange;
        bool bent = false;

        if (isLong && !note.finalNote)
        {
            bent = true;
            add(on, ExpressionEventKind::PitchBend, 0, bendValue(-1.0, range), kRankExpression);
            for (int step = 1; step <= kScoopSteps; ++step)
            {
                const std::int64_t at = on + samplesOf(kScoopMilliseconds * step / kScoopSteps);
                if (at < off)
                    add(at, ExpressionEventKind::PitchBend, 0,
                        bendValue(-1.0 + static_cast<double>(step) / kScoopSteps, range), kRankExpression);
            }
        }

        const bool bluesOrBebop = request.style.style == ImprovStyle::Blues || request.style.style == ImprovStyle::Bebop;
        if (note.finalNote && bluesOrBebop)
        {
            bent = true;
            for (int step = 1; step <= kScoopSteps; ++step)
            {
                const std::int64_t at = off - samplesOf(kFallMilliseconds * (kScoopSteps - step) / kScoopSteps);
                if (at > on && at < off)
                    add(at, ExpressionEventKind::PitchBend, 0,
                        bendValue(-kFallSemitones * step / kScoopSteps, range), kRankExpression);
            }
        }
        if (bent)
            add(off, ExpressionEventKind::PitchBend, 0, kPitchBendCentre, kRankReset);

        if (static_cast<double>(note.length) > kLongNoteBeats)
        {
            const std::int64_t begin = on + static_cast<std::int64_t>(std::llround(timing.samplesPerQuarter * kVibratoDelayBeats));
            const std::int64_t finish =
                off - static_cast<std::int64_t>(std::llround(timing.samplesPerQuarter * ExpressionShaper::kLegatoOverlapBeats)) -
                samplesOf(kVibratoMarginMilliseconds);
            if (begin < finish)
            {
                add(begin, ExpressionEventKind::Controller, kVibratoController, kVibratoDepth, kRankExpression);
                add(finish, ExpressionEventKind::Controller, kVibratoController, 0, kRankReset);
            }
        }
    }

    for (const ExpressionEvent& event : events)
        if (event.sample >= blockStart && event.sample < blockEnd)
            output.push_back(event);
}

void ExpressionStage::render(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                             int numSamples, Events& output) noexcept
{
    if (request.source == nullptr || numSamples <= 0)
        return;

    const PlanKey wanted{request.settings, request.style, request.intensity, request.source->progression.revision,
                         request.source};
    if (!hasKey || !(key == wanted))
    {
        reset();
        key = wanted;
        hasKey = true;
    }

    const std::int64_t blockEnd = blockStart + numSamples;
    const auto ppqAt = [&](std::int64_t sample) {
        return timing.anchorPpq + static_cast<double>(sample - timing.anchorSample) / timing.samplesPerQuarter;
    };
    const auto humanSamples = static_cast<std::int64_t>(std::ceil(
        std::clamp(static_cast<double>(request.settings.humanize), 0.0, 1.0) * ExpressionShaper::kHumanizeMilliseconds *
        timing.sampleRate / kMillisecondsPerSecond)) + 1;
    const auto feelSamples = static_cast<std::int64_t>(std::llround(
        static_cast<double>(request.settings.feelMilliseconds) * timing.sampleRate / kMillisecondsPerSecond));

    const double ppqLow = ppqAt(blockStart - feelSamples - humanSamples) - kLookbackBeats;
    const double ppqHigh = ppqAt(blockEnd - feelSamples + humanSamples);

    const std::size_t first = output.size();
    PhraseSlot slot = PhrasePlanner::slotContaining(request.settings, ppqLow);
    for (int guard = 0; guard < kMaxSlotsPerRender; ++guard)
    {
        const PhrasePlan& plan = planFor(request, slot);
        if (!plan.valid || plan.startPpq - kPickupBeats >= ppqHigh)
            break;
        for (const PlannedNote& note : plan.notes)
            addNote(request, timing, note, blockStart, blockEnd, output);
        slot = PhrasePlanner::slotAfter(request.settings, slot);
    }

    std::stable_sort(output.begin() + static_cast<std::ptrdiff_t>(first), output.end(),
                     [](const ExpressionEvent& a, const ExpressionEvent& b) {
                         return a.sample != b.sample ? a.sample < b.sample : a.rank < b.rank;
                     });
}
}
