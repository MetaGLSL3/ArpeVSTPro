#include "Core/Improv/ExpressionStage.h"

#include <algorithm>
#include <cmath>

#include "Core/Performance/Grid.h"
#include "Core/Random.h"

namespace arpe
{
namespace
{
bool followsBand(const PhraseRequest& request) noexcept
{
    return request.settings.safety != ImprovSafety::Free && request.soundingNotes != nullptr;
}
}

namespace
{
constexpr std::uint64_t kTimingStream = 0x54494d;
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr double kPickupBeats = 1.5;
constexpr int kTicksPerBeatForKey = 12;
constexpr int kMaxSlotsPerRender = 16;
constexpr double kEpsilon = 1.0e-6;
constexpr int kMaxCount = 255;
}

void ExpressionStage::resetPlans() noexcept
{
    for (PhrasePlan& plan : plans)
        plan = PhrasePlan{};
    used.fill(false);
    nextSlot = 0;
    hasKey = false;
}

void ExpressionStage::reset() noexcept
{
    resetPlans();
    interaction.reset();
    mode = InteractionMode::Off;
    switchSample = std::numeric_limits<std::int64_t>::min();
    sounding.fill(0);
}

int ExpressionStage::bendValue(double semitones, int bendRange) noexcept
{
    const double perSemitone = static_cast<double>(kPitchBendCentre) / static_cast<double>(std::max(1, bendRange));
    return std::clamp(static_cast<int>(std::lround(kPitchBendCentre + semitones * perSemitone)), 0, kPitchBendMaximum);
}

double ExpressionStage::swungPpq(double ppq, double swing) noexcept
{
    return swingWarp(ppq, swing);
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
                              std::int64_t blockStart, std::int64_t blockEnd, Events& output) noexcept
{
    const ImprovSettings& settings = request.settings;
    const auto sampleOf = [&](double ppq, bool applySwing) {
        const double warpedPpq = applySwing ? swungPpq(ppq, settings.swing) : ppq;
        return timing.anchorSample +
               static_cast<std::int64_t>(std::llround((warpedPpq - timing.anchorPpq) * timing.samplesPerQuarter));
    };
    const auto samplesOf = [&](double milliseconds) {
        return static_cast<std::int64_t>(std::llround(milliseconds * timing.sampleRate / kMillisecondsPerSecond));
    };

    Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(std::llround(note.ppq * kTicksPerBeatForKey)),
                              kTimingStream)};
    const double humanMilliseconds = note.structural
                                        ? 0.0
                                        : ExpressionShaper::humanizeMilliseconds(static_cast<double>(settings.humanize),
                                                                                 random.nextFloat());
    const double feelMilliseconds = note.structural ? 0.0 : static_cast<double>(settings.feelMilliseconds);
    std::int64_t shift = samplesOf(feelMilliseconds + humanMilliseconds);
    if (followsBand(request) && feelMilliseconds >= 0.0)
        shift = std::max<std::int64_t>(shift, 0);

    const std::int64_t on = sampleOf(note.ppq, !note.structural) + shift;
    const std::int64_t off =
        std::max(sampleOf(note.ppq + static_cast<double>(note.length), true) + shift, on + 1);
    if (on < switchSample)
        return;

    int pitch = note.note;
    if (settings.interaction != InteractionMode::Off || followsBand(request))
        pitch = interaction.plannedPitch(request, timing, note, on, off, blockStart, blockEnd);
    if (pitch < 0)
        return;

    FixedVector<ExpressionEvent, 24> events;
    const auto add = [&](std::int64_t sample, ExpressionEventKind kind, int data, int value, int rank) {
        events.push_back({sample, kind, static_cast<std::uint8_t>(data), value, static_cast<std::uint8_t>(rank)});
    };

    add(on, ExpressionEventKind::NoteOn, pitch, note.velocity, kRankNoteOn);
    events[0].beats = note.length;
    add(off, ExpressionEventKind::NoteOff, pitch, 0, kRankNoteOff);

    if (settings.expression)
    {
        const bool isLong = static_cast<double>(note.length) >= kLongNoteBeats;
        const int range = settings.bendRange;
        bool bent = false;

        const bool bends = settings.safety != ImprovSafety::Strict;
        if (bends && isLong && !note.finalNote)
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
        if (bends && note.finalNote && bluesOrBebop)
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
    render(request, timing, blockStart, numSamples, nullptr, 0, output);
}

void ExpressionStage::switchMode(InteractionMode next, std::int64_t blockStart, Events& output) noexcept
{
    flush(blockStart, output);
    mode = next;
}

void ExpressionStage::flush(std::int64_t blockStart, Events& output) noexcept
{
    interaction.releaseHarmony(blockStart, output);
    bool flushed = false;
    for (std::size_t pitch = 0; pitch < sounding.size(); ++pitch)
    {
        if (sounding[pitch] == 0)
            continue;
        output.push_back({blockStart, ExpressionEventKind::NoteOff, static_cast<std::uint8_t>(pitch), 0, kRankNoteOff});
        flushed = true;
    }
    if (flushed)
    {
        output.push_back({blockStart, ExpressionEventKind::PitchBend, 0, kPitchBendCentre, kRankReset});
        output.push_back({blockStart, ExpressionEventKind::Controller, kVibratoController, 0, kRankReset});
    }
    sounding.fill(0);
    interaction.clearPhrases();
    switchSample = blockStart;
}

void ExpressionStage::trackSounding(const Events& output, std::size_t first) noexcept
{
    for (std::size_t index = first; index < output.size(); ++index)
    {
        const ExpressionEvent& event = output[index];
        auto& count = sounding[static_cast<std::size_t>(event.data % kMidiNoteCount)];
        if (event.kind == ExpressionEventKind::NoteOn)
            count = static_cast<std::uint8_t>(std::min(count + 1, static_cast<int>(kMaxCount)));
        else if (event.kind == ExpressionEventKind::NoteOff && count > 0)
            --count;
    }
}

void ExpressionStage::renderPlans(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                                  std::int64_t blockEnd, Events& output) noexcept
{
    const auto humanSamples = static_cast<std::int64_t>(std::ceil(
        std::clamp(static_cast<double>(request.settings.humanize), 0.0, 1.0) * ExpressionShaper::kHumanizeMilliseconds *
        timing.sampleRate / kMillisecondsPerSecond)) + 1;
    const auto feelSamples = static_cast<std::int64_t>(std::llround(
        static_cast<double>(request.settings.feelMilliseconds) * timing.sampleRate / kMillisecondsPerSecond));

    const double ppqLow = InteractionStage::ppqAt(timing, blockStart - feelSamples - humanSamples) - kLookbackBeats;
    const double ppqHigh = InteractionStage::ppqAt(timing, blockEnd - feelSamples + humanSamples);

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
}

void ExpressionStage::renderTrade(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                                  std::int64_t blockEnd) noexcept
{
    std::array<TradeBlock, InteractionStage::kMaxTradeBlocks> due{};
    const int count = interaction.dueTradeBlocks(request, timing, blockStart, blockEnd, due.data(),
                                                 InteractionStage::kMaxTradeBlocks);
    for (int index = 0; index < count; ++index)
    {
        const TradeBlock& block = due[static_cast<std::size_t>(index)];
        ReactivePhrase& phrase = interaction.openPhrase(InteractionStage::sampleAt(timing, block.startPpq),
                                                        InteractionStage::sampleAt(timing, block.endPpq), -1, false);
        if (interaction.developTradeMotif(request, timing, block, phrase))
            continue;

        PhraseSlot slot = PhrasePlanner::slotContaining(request.settings, block.startPpq - kLookbackBeats);
        for (int guard = 0; guard < kMaxSlotsPerRender; ++guard)
        {
            const PhrasePlan& plan = planFor(request, slot);
            if (!plan.valid || plan.startPpq - kPickupBeats >= block.endPpq)
                break;
            for (const PlannedNote& note : plan.notes)
                if (note.ppq >= block.startPpq - kEpsilon && note.ppq < block.endPpq - kEpsilon)
                    interaction.addPlannedNote(request, timing, note, phrase);
            slot = PhrasePlanner::slotAfter(request.settings, slot);
        }
    }
}

void ExpressionStage::render(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                             int numSamples, const LeadEvent* leadEvents, int leadCount, Events& output) noexcept
{
    if (numSamples <= 0)
        return;

    const std::int64_t blockEnd = blockStart + numSamples;
    const std::size_t first = output.size();
    const InteractionMode wantedMode = request.settings.interaction;
    if (wantedMode != mode)
        switchMode(wantedMode, blockStart, output);

    if (request.source != nullptr)
    {
        const PlanKey wanted{request.settings, request.style, request.source->progression.revision, request.source,
                             request.songPlan, request.songRevision};
        if (!hasKey || !(key == wanted))
        {
            if (hasKey)
                flush(blockStart, output);
            resetPlans();
            key = wanted;
            hasKey = true;
        }
    }

    interaction.forgetPending(blockStart);
    interaction.receive(request, timing, leadEvents, leadCount, blockStart, blockEnd, output);

    if (request.source != nullptr)
    {
        switch (wantedMode)
        {
        case InteractionMode::Off:
        case InteractionMode::Listen:
            renderPlans(request, timing, blockStart, blockEnd, output);
            break;
        case InteractionMode::CallAndResponse:
            interaction.answerCalls(request, timing, blockEnd);
            renderPlans(request, timing, blockStart, blockEnd, output);
            break;
        case InteractionMode::Trade:
            renderTrade(request, timing, blockStart, blockEnd);
            break;
        case InteractionMode::Harmony:
            renderPlans(request, timing, blockStart, blockEnd, output);
            break;
        }
    }
    const bool reactive = wantedMode == InteractionMode::CallAndResponse || wantedMode == InteractionMode::Trade;
    interaction.renderPhrases(request, timing, blockStart, blockEnd, reactive, output);

    std::stable_sort(output.begin() + static_cast<std::ptrdiff_t>(first), output.end(),
                     [](const ExpressionEvent& a, const ExpressionEvent& b) {
                         return a.sample != b.sample ? a.sample < b.sample : a.rank < b.rank;
                     });
    trackSounding(output, first);
}
}
