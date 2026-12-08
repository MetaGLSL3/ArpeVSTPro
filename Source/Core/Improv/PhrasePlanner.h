#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Improv/HarmonicContext.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Improv/PhraseStyle.h"
#include "Core/Improv/ImprovSettings.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/KeyAnalyzer.h"

namespace arpe
{
struct SongPlan;
struct SoundingNote;

inline constexpr int kMaxPhraseNotes = 128;

struct PlannedNote
{
    double ppq = 0.0;
    float length = 0.0f;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    std::uint8_t articulation = 0;
    std::uint8_t motif = 0;
    bool structural = false;
    bool ghost = false;
    bool finalNote = false;
    bool line = false;

    friend bool operator==(const PlannedNote&, const PlannedNote&) = default;
};
struct PhraseSlot
{
    std::int64_t index = 0;
    std::int64_t startBar = 0;
    std::int64_t nextStartBar = 0;
    int lengthBars = 1;
};

enum class PhraseGoal : std::uint8_t
{
    Establish,
    Develop,
    Intensify,
    Answer,
    Resolve,
    LeaveSpace
};

struct PhraseArcPlan
{
    std::int64_t index = 0;
    std::uint8_t position = 0;
    PhraseGoal goal = PhraseGoal::Establish;
    float intensity = 0.5f;
    float density = 1.0f;
    float tension = 0.5f;
    SectionType section = SectionType::Verse;
    int sectionIndex = -1;
    int barInSection = -1;
    int barsInSection = 0;
    float sectionIntensity = 0.5f;
    bool hasSongSection = false;
    bool sectionCadence = false;

    friend bool operator==(const PhraseArcPlan&, const PhraseArcPlan&) = default;
};

struct PhrasePlan
{
    FixedVector<PlannedNote, kMaxPhraseNotes> notes;
    PhraseSlot slot{};
    PhraseArcPlan arc{};
    double startPpq = 0.0;
    double endPpq = 0.0;
    double nextStartPpq = 0.0;
    Contour contour = Contour::Arch;
    int climaxIndex = -1;
    int pickupEighths = 0;
    int repairs = 0;
    int restsInserted = 0;
    int lineFallbackRests = 0;
    std::array<int, kWrongNoteKinds> repairsByFailure{};
    std::array<int, kWrongNoteKinds> restsByFailure{};
    std::array<int, kPartCount> clashesByPart{};
    bool valid = false;
};

struct PhraseRequest
{
    const AnalyzedProgression* source = nullptr;
    const SongPlan* songPlan = nullptr;
    const SoundingNote* soundingNotes = nullptr;
    std::size_t soundingCount = 0;
    std::uint32_t songRevision = 0;
    bool arcPlanning = false;
    ImprovSettings settings{};
    StyleProfile style{};
};

struct ProgressionTimeline
{
    static double loopLength(const Progression& progression) noexcept;
    static ChordSpan at(const Progression& progression, double ppq) noexcept;
};

class TimelineIndex
{
public:
    explicit TimelineIndex(const Progression& source) noexcept;
    ~TimelineIndex();

    TimelineIndex(const TimelineIndex&) = delete;
    TimelineIndex& operator=(const TimelineIndex&) = delete;

    bool covers(const Progression& source) const noexcept { return progression == &source; }
    ChordSpan at(double ppq) const noexcept;

private:
    const Progression* progression;
    const TimelineIndex* previous;
    std::array<double, kMaxChords> ends{};
};

class PhrasePlanner
{
public:
    static constexpr int kFrameBars = 32;
    static constexpr std::int64_t kPhrasesPerFrame = 64;
    static constexpr int kPhrasesPerArc = 6;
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
    static constexpr double kMaximumRest = 0.75;

    static PhraseSlot slotAt(const ImprovSettings& settings, std::int64_t bar) noexcept;
    static double gapBeats(const ImprovSettings& settings, int lengthBars) noexcept;
    static PhraseSlot slotContaining(const ImprovSettings& settings, double ppq) noexcept;
    static PhraseSlot slotAfter(const ImprovSettings& settings, const PhraseSlot& slot) noexcept;
    static PhraseArcPlan arcFor(std::int64_t phraseIndex) noexcept;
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
        StyleProfile style{};
        std::uint32_t revision = 0;
        const AnalyzedProgression* source = nullptr;
        const SongPlan* songPlan = nullptr;
        std::uint32_t songRevision = 0;
        const SoundingNote* soundingNotes = nullptr;
        std::size_t soundingCount = 0;
        bool arcPlanning = false;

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
