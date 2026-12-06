#pragma once

#include <array>
#include <cstdint>
#include <limits>

#include "Core/FixedVector.h"
#include "Core/Improv/ExpressionShaper.h"
#include "Core/Improv/InteractionStage.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Improv/StageTypes.h"

namespace arpe
{
class ExpressionStage
{
public:
    static constexpr int kMaxEvents = kMaxStageEvents;
    static constexpr int kPitchBendCentre = 8192;
    static constexpr int kPitchBendMaximum = 16383;
    static constexpr double kScoopMilliseconds = 60.0;
    static constexpr int kScoopSteps = 4;
    static constexpr double kFallMilliseconds = 120.0;
    static constexpr double kFallSemitones = 2.0;
    static constexpr double kLongNoteBeats = 1.0;
    static constexpr int kVibratoController = 1;
    static constexpr int kVibratoDepth = 64;
    static constexpr double kVibratoDelayBeats = 0.25;
    static constexpr double kVibratoMarginMilliseconds = 2.0 * ExpressionShaper::kHumanizeMilliseconds;
    static constexpr double kLookbackBeats = 16.0;
    static constexpr int kCachedPlans = 8;

    using Events = StageEvents;

    void reset() noexcept;
    void render(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart, int numSamples,
                Events& output) noexcept;
    void render(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart, int numSamples,
                const LeadEvent* leadEvents, int leadCount, Events& output) noexcept;
    void flush(std::int64_t blockStart, Events& output) noexcept;
    const InteractionStage& interactionStage() const noexcept { return interaction; }

    template <typename Visit>
    void visitPlanned(double fromPpq, double toPpq, Visit&& visit) const noexcept
    {
        for (std::size_t index = 0; index < plans.size(); ++index)
        {
            if (!used[index] || !plans[index].valid)
                continue;
            for (const PlannedNote& note : plans[index].notes)
                if (!note.ghost && note.ppq >= fromPpq && note.ppq < toPpq)
                    visit(note);
        }
    }

    static int bendValue(double semitones, int bendRange) noexcept;
    static double swungPpq(double ppq, double swing) noexcept;

private:
    struct PlanKey
    {
        ImprovSettings settings{};
        StyleProfile style{};
        std::uint32_t revision = 0;
        const AnalyzedProgression* source = nullptr;
        const SongPlan* songPlan = nullptr;
        std::uint32_t songRevision = 0;
        const SoundingNote* soundingNotes = nullptr;
        std::size_t soundingCount = 0;

        friend bool operator==(const PlanKey&, const PlanKey&) = default;
    };

    void resetPlans() noexcept;
    const PhrasePlan& planFor(const PhraseRequest& request, const PhraseSlot& slot) noexcept;
    void addNote(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                 std::int64_t blockStart, std::int64_t blockEnd, Events& output) noexcept;
    void switchMode(InteractionMode next, std::int64_t blockStart, Events& output) noexcept;
    void renderPlans(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                     std::int64_t blockEnd, Events& output) noexcept;
    void renderTrade(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                     std::int64_t blockEnd) noexcept;
    void trackSounding(const Events& output, std::size_t first) noexcept;

    std::array<PhrasePlan, kCachedPlans> plans{};
    std::array<bool, kCachedPlans> used{};
    int nextSlot = 0;
    PlanKey key;
    bool hasKey = false;
    InteractionStage interaction;
    InteractionMode mode = InteractionMode::Off;
    std::int64_t switchSample = std::numeric_limits<std::int64_t>::min();
    std::array<std::uint8_t, kMidiNoteCount> sounding{};
};
}
