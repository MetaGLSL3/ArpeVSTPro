#pragma once

#include <array>
#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Improv/ExpressionShaper.h"
#include "Core/Improv/PhrasePlanner.h"

namespace arpe
{
enum class ExpressionEventKind : std::uint8_t
{
    NoteOn,
    NoteOff,
    PitchBend,
    Controller
};

struct ExpressionEvent
{
    std::int64_t sample = 0;
    ExpressionEventKind kind = ExpressionEventKind::NoteOn;
    std::uint8_t data = 0;
    int value = 0;
    std::uint8_t rank = 0;
};

struct StageTiming
{
    double samplesPerQuarter = 24000.0;
    double sampleRate = 48000.0;
    std::int64_t anchorSample = 0;
    double anchorPpq = 0.0;
};

class ExpressionStage
{
public:
    static constexpr int kMaxEvents = 512;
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
    static constexpr double kSwingDivisor = 3.0;
    static constexpr double kOffbeat = 0.5;

    using Events = FixedVector<ExpressionEvent, kMaxEvents>;

    void reset() noexcept;
    void render(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart, int numSamples,
                Events& output) noexcept;

    static int bendValue(double semitones, int bendRange) noexcept;
    static double swungPpq(double ppq, double swing) noexcept;

private:
    struct PlanKey
    {
        ImprovSettings settings{};
        StyleProfile style{};
        double intensity = 0.0;
        std::uint32_t revision = 0;
        const AnalyzedProgression* source = nullptr;

        friend bool operator==(const PlanKey&, const PlanKey&) = default;
    };

    const PhrasePlan& planFor(const PhraseRequest& request, const PhraseSlot& slot) noexcept;
    void addNote(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                 std::int64_t blockStart, std::int64_t blockEnd, Events& output) const noexcept;

    std::array<PhrasePlan, kCachedPlans> plans{};
    std::array<bool, kCachedPlans> used{};
    int nextSlot = 0;
    PlanKey key;
    bool hasKey = false;
};
}
