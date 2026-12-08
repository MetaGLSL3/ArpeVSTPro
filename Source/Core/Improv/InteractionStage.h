#pragma once

#include <array>
#include <cstdint>
#include <limits>

#include "Core/FixedVector.h"
#include "Core/Improv/InteractionListener.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Improv/StageTypes.h"

namespace arpe
{
inline constexpr int kMaxReactiveNotes = 64;
inline constexpr int kReactivePhrases = 8;
inline constexpr std::int64_t kNoLimit = std::numeric_limits<std::int64_t>::max();

enum class ReactiveState : std::uint8_t
{
    Pending,
    Played,
    Dropped
};

struct ReactiveNote
{
    std::int64_t on = 0;
    std::int64_t off = 0;
    std::uint8_t pitch = 0;
    std::uint8_t velocity = 0;
    ReactiveState state = ReactiveState::Pending;
    float beats = 0.0f;
};

struct ReactivePhrase
{
    FixedVector<ReactiveNote, kMaxReactiveNotes> notes;
    std::int64_t start = 0;
    std::int64_t limit = kNoLimit;
    std::int64_t callEnd = -1;
    bool interruptible = false;
};

struct CapturedNote
{
    double offset = 0.0;
    double length = 0.0;
    std::int8_t step = 0;
    std::int8_t alteration = 0;
    std::uint8_t velocity = 0;
    std::uint8_t pitch = 0;
};

using Capture = FixedVector<CapturedNote, kMaxReactiveNotes>;

struct TradeBlock
{
    std::int64_t index = 0;
    double startPpq = 0.0;
    double endPpq = 0.0;
};

class InteractionStage
{
public:
    static constexpr double kListenDensity = 0.3;
    static constexpr int kListenDistance = 7;
    static constexpr int kAnswerCapBars = 4;
    static constexpr double kQuantumBeats = 0.25;
    static constexpr double kSilenceBeats = 1.0;
    static constexpr double kAnswerWaitBeats = 2.0;
    static constexpr int kMaxSoundingLeads = 32;
    static constexpr int kMaxPendingNotes = 64;
    static constexpr int kMaxTradeBlocks = 4;

    static std::int64_t sampleAt(const StageTiming& timing, double ppq) noexcept;
    static double ppqAt(const StageTiming& timing, std::int64_t sample) noexcept;
    static int harmonyPitch(const AnalyzedProgression& source, double ppq, int lead, HarmonyInterval interval,
                            const std::array<bool, kMidiNoteCount>& taken, ImprovSafety safety = ImprovSafety::Free,
                            ImprovStyle style = ImprovStyle::Bebop) noexcept;

    InteractionStage() noexcept { reset(); }

    void reset() noexcept;
    void clearPhrases() noexcept;
    const InteractionListener& listener() const noexcept { return leads; }
    const std::array<int, kPartCount>& rejectionsByPart() const noexcept { return rejections; }

    void receive(const PhraseRequest& request, const StageTiming& timing, const LeadEvent* events, int eventCount,
                 std::int64_t blockStart, std::int64_t blockEnd, StageEvents& output) noexcept;
    void releaseHarmony(std::int64_t sample, StageEvents& output) noexcept;

    void forgetPending(std::int64_t blockStart) noexcept;
    int plannedPitch(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                    std::int64_t on, std::int64_t off, std::int64_t blockStart, std::int64_t blockEnd) noexcept;

    void answerCalls(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockEnd) noexcept;

    int dueTradeBlocks(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                       std::int64_t blockEnd, TradeBlock* blocks, int capacity) noexcept;
    ReactivePhrase& openPhrase(std::int64_t start, std::int64_t limit, std::int64_t callEnd, bool interruptible) noexcept;
    bool developTradeMotif(const PhraseRequest& request, const StageTiming& timing, const TradeBlock& block,
                           ReactivePhrase& phrase) noexcept;
    void addPlannedNote(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                        ReactivePhrase& phrase) const noexcept;

    void renderPhrases(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                       std::int64_t blockEnd, bool allowNoteOn, StageEvents& output) noexcept;

private:
    struct PendingNote
    {
        double ppq = 0.0;
        std::int64_t off = 0;
        int pitch = -1;
    };

    void considerCall(const PhraseRequest& request, const StageTiming& timing, int first, int last,
                      std::int64_t callEnd, std::int64_t blockEnd) noexcept;
    int capture(const AnalyzedProgression& source, int first, int last, double originPpq, double capBeats,
                double cutoffPpq, Capture& output) const noexcept;
    void realise(const PhraseRequest& request, const StageTiming& timing, const Capture& captured, int firstPitch,
                 double startPpq, std::uint64_t key, ReactivePhrase& phrase) noexcept;
    std::int64_t shiftSamples(const PhraseRequest& request, const StageTiming& timing, double ppq) const noexcept;
    bool interrupted(const ReactivePhrase& phrase, std::int64_t sample) const noexcept;
    bool answering(std::int64_t sample) const noexcept;
    int listenPitch(const PhraseRequest& request, const PlannedNote& note, std::int64_t on,
                    std::int64_t beat) const noexcept;

    InteractionListener leads;
    std::array<ReactivePhrase, kReactivePhrases> phrases{};
    int phraseCount = 0;
    int phraseOldest = 0;
    std::int64_t lastCallEnd = -1;
    std::int64_t lastTradeBlock = std::numeric_limits<std::int64_t>::min();
    FixedVector<PendingNote, kMaxPendingNotes> pending;
    std::array<int, kMidiNoteCount> harmonyOf{};
    std::array<bool, kMidiNoteCount> harmonySounding{};
    std::array<int, kPartCount> rejections{};
};
}
