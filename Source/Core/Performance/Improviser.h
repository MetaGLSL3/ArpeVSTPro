#pragma once

#include <array>
#include <cstdint>
#include <limits>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Performance/Grid.h"
#include "Core/Random.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct ImprovSettings
{
    GridRate rate = GridRate::Sixteenth;
    double swing = 0.0;
    float density = 0.45f;
    float tension = 0.5f;
    float chromatic = 0.2f;
    bool approach = true;
    int phraseBars = 2;
    float rest = 0.25f;
    int low = 60;
    int high = 96;
    std::uint64_t seed = 1;
    bool seedLock = true;
    float gate = 0.7f;
    Meter meter{};
    float syncopation = 0.35f;
    float rhythmVariety = 0.5f;
    float creativity = 0.5f;
    float leaps = 0.35f;
    float motif = 0.5f;
    ImprovStyle style = ImprovStyle::Bebop;
    ArticulationMode articulation = ArticulationMode::Normal;
    float feelMilliseconds = 0.0f;
    float humanize = 0.3f;
    bool expression = false;
    int bendRange = 2;
    float intensity = 0.5f;
    bool build = false;
    int buildBars = 32;
    InteractionMode interaction = InteractionMode::Off;
    int tradeBars = 4;
    HarmonyInterval harmony = HarmonyInterval::Third;
    int leadChannel = kAnyLeadChannel;
    int splitNote = 60;

    friend bool operator==(const ImprovSettings&, const ImprovSettings&) = default;
};

struct ImprovContext
{
    Chord current;
    Chord next;
    double chordEnd;
    std::int64_t cycle;
    double cycleStart;
    bool nextKnown = true;
};

struct MelodicMemory
{
    int previousNote;
    int previousInterval;
    bool hasPreviousNote;
    bool hasPreviousInterval;
};

class Improviser
{
public:
    static constexpr double kNoChordChange = std::numeric_limits<double>::infinity();

    void reset() noexcept;

    template <typename ContextAt, typename Emit>
    void generate(const ImprovSettings& settings, double ppqStart, double ppqEnd, ContextAt&& contextAt, Emit&& emit)
    {
        const Grid grid{settings.rate, settings.swing};
        grid.forEachStep(ppqStart, ppqEnd, [&](const GridStep& step) {
            const ImprovContext context = contextAt(step.ppq);
            const auto note = playSlot(settings, grid, step, context);
            if (note.note >= 0)
                emit(NoteEvent{step.ppq, static_cast<std::uint8_t>(note.note), note.velocity, 1,
                               PartId::Improv,
                               static_cast<float>(grid.stepLength() * static_cast<double>(settings.gate)), 0});
        });
    }

    static bool isStrong(double beat, const Meter& meter) noexcept;
    static bool isResting(const ImprovSettings& settings, double beat) noexcept;
    static double noteWeight(const ImprovSettings& settings, const Chord& chord, int note, bool strong,
                             const MelodicMemory& memory) noexcept;
    static int thirdOf(const Chord& chord) noexcept;

private:
    struct SlotNote
    {
        int note;
        std::uint8_t velocity;
    };

    SlotNote playSlot(const ImprovSettings& settings, const Grid& grid, const GridStep& step,
                      const ImprovContext& context) noexcept;
    static std::uint64_t slotKey(const ImprovSettings& settings, const Grid& grid, std::int64_t index,
                                 const ImprovContext& context) noexcept;
    static bool decides(const ImprovSettings& settings, const Grid& grid, std::int64_t index,
                        const ImprovContext& context) noexcept;
    static bool isLastPlayedBeforeChange(const ImprovSettings& settings, const Grid& grid, std::int64_t index,
                                         const ImprovContext& context) noexcept;
    int chooseNote(const ImprovSettings& settings, const ImprovContext& context, bool strong, bool lastBeforeChange,
                   Random& random) noexcept;
    int sampleWeighted(int low, int high, Random& random) noexcept;
    void remember(int note, const Chord& chord) noexcept;

    MelodicMemory memory{};
    bool resolutionPending = false;
    bool hasPlayedChord = false;
    Chord lastPlayedChord{};
    bool hasCycle = false;
    std::int64_t memoryCycle = 0;
    std::array<double, 128> weights{};
};
}
