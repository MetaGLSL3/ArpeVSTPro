#pragma once

#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Performance/Grid.h"

namespace arpe
{
enum class ArpMode : std::uint8_t
{
    Up,
    Down,
    UpDown,
    DownUp,
    Converge,
    Diverge,
    AsPlayed,
    Random,
    Pedal,
    VoicePath
};

inline constexpr int kArpModeCount = 10;

enum class VelocityPattern : std::uint8_t
{
    Flat,
    Accent4,
    Accent3,
    RampUp,
    RampDown,
    Human
};

inline constexpr int kVelocityPatternCount = 6;

using VoiceNotes = FixedVector<int, kMaxVoices>;
using ArpPool = FixedVector<int, kMaxArpPool>;

struct ArpSettings
{
    ArpMode mode = ArpMode::Up;
    GridRate rate = GridRate::Eighth;
    int octaves = 2;
    float gate = 0.7f;
    int ratchet = 1;
    VelocityPattern velocity = VelocityPattern::Accent4;
    double swing = 0.0;
    std::uint64_t seed = 1;
};

class Arpeggiator
{
public:
    static constexpr int kMinOctaves = 1;
    static constexpr int kMaxOctaves = 4;
    static constexpr int kMinRatchet = 1;
    static constexpr int kMaxRatchet = 4;
    static constexpr float kMinGate = 0.05f;
    static constexpr float kMaxGate = 1.0f;

    static ArpPool buildPool(const VoiceNotes& voiceNotes, ArpMode mode, int octaves) noexcept;
    static int cycleLength(ArpMode mode, int poolSize) noexcept;
    static int noteAt(ArpMode mode, const ArpPool& pool, std::int64_t stepIndex, std::uint64_t seed) noexcept;
    static std::uint8_t velocityAt(VelocityPattern pattern, std::int64_t stepIndex, int cycle,
                                   std::uint64_t seed) noexcept;

    template <typename NotesAt, typename Emit>
    static void generate(const ArpSettings& settings, double ppqStart, double ppqEnd, NotesAt&& notesAt, Emit&& emit)
    {
        const Grid grid{settings.rate, settings.swing};
        const int ratchet = clampedRatchet(settings.ratchet);
        const double subStep = grid.stepLength() / ratchet;
        const double length = subStep * static_cast<double>(clampedGate(settings.gate));

        grid.forEachStep(ppqStart - grid.stepLength(), ppqEnd, [&](const GridStep& step) {
            const ArpPool pool = buildPool(notesAt(step.ppq), settings.mode, settings.octaves);
            const int cycle = cycleLength(settings.mode, static_cast<int>(pool.size()));
            if (cycle == 0)
                return;

            const int note = noteAt(settings.mode, pool, step.index, settings.seed);
            const std::uint8_t velocity = velocityAt(settings.velocity, step.index, cycle, settings.seed);

            for (int repeat = 0; repeat < ratchet; ++repeat)
            {
                const double time = step.ppq + subStep * repeat;
                if (time < ppqStart || time >= ppqEnd)
                    continue;

                emit(NoteEvent{time, static_cast<std::uint8_t>(note), velocity, 1, NoteSource::Arpeggio,
                               static_cast<float>(length), voiceOf(settings.mode, pool, step.index)});
            }
        });
    }

private:
    static int clampedRatchet(int ratchet) noexcept;
    static float clampedGate(float gate) noexcept;
    static std::uint8_t voiceOf(ArpMode mode, const ArpPool& pool, std::int64_t stepIndex) noexcept;
};
}
