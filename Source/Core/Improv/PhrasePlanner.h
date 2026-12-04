#pragma once

#include <array>
#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Improv/RhythmVocabulary.h"
#include "Core/Performance/Improviser.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/KeyAnalyzer.h"

namespace arpe
{
inline constexpr int kMaxPhraseNotes = 128;
inline constexpr int kContourCount = 6;

enum class Contour : std::uint8_t
{
    Arch,
    InvertedArch,
    Ascending,
    Descending,
    Wave,
    Plateau
};

struct PlannedNote
{
    double ppq = 0.0;
    float length = 0.0f;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    std::uint8_t articulation = 0;
    std::uint8_t motif = 0;
    bool structural = false;

    friend bool operator==(const PlannedNote&, const PlannedNote&) = default;
};

struct PhraseStyle
{
    float pickupProbability = 0.35f;
    std::array<float, kContourCount> contourWeights{0.3f, 0.1f, 0.15f, 0.2f, 0.15f, 0.1f};
    std::array<float, 3> finalToneWeights{0.35f, 0.4f, 0.25f};
    float anticipationProbability = 0.15f;
    int bandWidthMinimum = 12;
    int bandWidthMaximum = 19;
    RhythmStyle rhythm{};

    friend bool operator==(const PhraseStyle&, const PhraseStyle&) = default;
};

struct PhraseSlot
{
    std::int64_t index = 0;
    std::int64_t startBar = 0;
    std::int64_t nextStartBar = 0;
    int lengthBars = 1;
};

struct PhrasePlan
{
    FixedVector<PlannedNote, kMaxPhraseNotes> notes;
    PhraseSlot slot{};
    double startPpq = 0.0;
    double endPpq = 0.0;
    double nextStartPpq = 0.0;
    Contour contour = Contour::Arch;
    int climaxIndex = -1;
    int pickupEighths = 0;
    bool valid = false;
};

struct PhraseRequest
{
    const AnalyzedProgression* source = nullptr;
    ImprovSettings settings{};
    PhraseStyle style{};
    double intensity = 0.5;
};

struct ChordSpan
{
    int index = -1;
    double start = 0.0;
    double end = 0.0;
    std::int64_t cycle = 0;
};

struct ProgressionTimeline
{
    static double loopLength(const Progression& progression) noexcept;
    static ChordSpan at(const Progression& progression, double ppq) noexcept;
};

class PhrasePlanner
{
public:
    static constexpr int kFrameBars = 32;
    static constexpr std::int64_t kPhrasesPerFrame = 64;
    static constexpr int kMinimumBars = 1;
    static constexpr int kMaximumBars = 8;
    static constexpr double kShorterWeight = 0.2;
    static constexpr double kLongerWeight = 0.2;
    static constexpr double kMinimumGapBeats = 1.0;
    static constexpr double kEighthBeats = 0.5;
    static constexpr int kMaximumPickupEighths = 3;
    static constexpr int kRhythmNoteLimit = 112;
    static constexpr double kMinimumFinalBeats = 1.0;
    static constexpr double kApproachWindowBeats = 1.0;

    static PhraseSlot slotAt(const ImprovSettings& settings, std::int64_t bar) noexcept;
    static PhraseSlot slotContaining(const ImprovSettings& settings, double ppq) noexcept;
    static PhraseSlot slotAfter(const ImprovSettings& settings, const PhraseSlot& slot) noexcept;
    static void plan(const PhraseRequest& request, const PhraseSlot& slot, PhrasePlan& output) noexcept;
    static double contourHeight(Contour contour, double progress) noexcept;

    void reset() noexcept;
    const PhrasePlan& currentPlan() const noexcept { return current; }
    const PhrasePlan& upcomingPlan() const noexcept { return upcoming; }
    int planCount() const noexcept { return plans; }

    template <typename Emit>
    void generate(const PhraseRequest& request, double ppqStart, double ppqEnd, Emit&& emit) noexcept
    {
        prepare(request, ppqStart, ppqEnd);
        emitRange(current, ppqStart, ppqEnd, emit);
        emitRange(upcoming, ppqStart, ppqEnd, emit);
    }

private:
    struct PlanKey
    {
        ImprovSettings settings{};
        PhraseStyle style{};
        double intensity = 0.0;
        std::uint32_t revision = 0;
        const AnalyzedProgression* source = nullptr;

        friend bool operator==(const PlanKey&, const PlanKey&) = default;
    };

    template <typename Emit>
    static void emitRange(const PhrasePlan& plan, double ppqStart, double ppqEnd, Emit& emit) noexcept
    {
        if (!plan.valid)
            return;
        for (const PlannedNote& note : plan.notes)
            if (note.ppq >= ppqStart && note.ppq < ppqEnd)
                emit(note);
    }

    void prepare(const PhraseRequest& request, double ppqStart, double ppqEnd) noexcept;

    PhrasePlan current;
    PhrasePlan upcoming;
    PlanKey key;
    bool hasKey = false;
    int plans = 0;
};
}
