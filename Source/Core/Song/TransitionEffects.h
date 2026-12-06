#pragma once

#include <algorithm>
#include <cstdint>

#include "Core/Band/CompEngine.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Band/GrooveLibrary.h"
#include "Core/Performance/Arpeggiator.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Song/TransitionPlanner.h"

namespace arpe
{
struct TransitionNote
{
    double ppq;
    float length;
    std::uint8_t pitch;
    std::uint8_t velocity;
};

class TransitionEffects
{
public:
    static constexpr int kRiserRateFactor = 2;
    static constexpr double kPickupLead = 0.5;
    static constexpr double kLastBeat = 1.0;
    static constexpr int kOctave = 12;
    static constexpr int kChromaticApproach = 1;

    static bool inWindow(const TransitionWindow& window, double ppq) noexcept;
    static bool isRiser(const TransitionWindow& window, double ppq) noexcept;
    static bool hasDoubledRate(GridRate rate) noexcept;
    static GridRate doubledRate(GridRate rate) noexcept;
    static ArpSettings riserSettings(const ArpSettings& base) noexcept;
    static double releasePoint(const TransitionWindow& window) noexcept;
    static bool allowsOnset(const TransitionWindow& window, double ppq) noexcept;
    static bool shape(const TransitionWindow& window, double ppq, float& length) noexcept;
    static bool shape(const TransitionWindow& window, NoteEvent& event) noexcept;
    static CompChord risingVoicing(const CompChord& voicing, int step, int high) noexcept;
    static int approachPitch(int nextRootPitch) noexcept;

    template <typename NotesAt, typename Emit>
    static void generateArp(const ArpSettings& base, const TransitionWindow& window, double start, double end,
                            NotesAt&& notesAt, Emit&& emit)
    {
        const auto forward = [&](NoteEvent event) {
            if (shape(window, event))
                emit(event);
        };
        if (window.kind != TransitionKind::Riser || end <= window.start || start >= window.end)
        {
            Arpeggiator::generate(base, start, end, notesAt, forward);
            return;
        }
        const double riserStart = std::max(start, window.start);
        const double riserEnd = std::min(end, window.end);
        if (start < riserStart)
            Arpeggiator::generate(base, start, riserStart, notesAt, forward);
        Arpeggiator::generate(riserSettings(base), riserStart, riserEnd, notesAt, forward);
        if (riserEnd < end)
            Arpeggiator::generate(base, riserEnd, end, notesAt, forward);
    }

    template <typename Emit>
    static void riserComp(const CompChord& voicing, double barStart, double beatsPerBar, int high,
                          std::uint8_t velocity, Emit&& emit)
    {
        const double barEnd = barStart + beatsPerBar;
        int step = 0;
        for (double beat = barStart; beat < barEnd; beat += kLastBeat, ++step)
        {
            const float length = static_cast<float>(std::min(kLastBeat, barEnd - beat));
            for (const int pitch : risingVoicing(voicing, step, high))
                emit(TransitionNote{beat, length, static_cast<std::uint8_t>(pitch), velocity});
        }
    }

    template <typename Emit>
    static void bassPickup(int nextRootPitch, double barEnd, std::uint8_t velocity, Emit&& emit)
    {
        const double lastBeat = barEnd - kLastBeat;
        emit(TransitionNote{lastBeat, static_cast<float>(kPickupLead),
                            static_cast<std::uint8_t>(approachPitch(nextRootPitch)), velocity});
        emit(TransitionNote{barEnd - kPickupLead, static_cast<float>(kPickupLead + kLastBeat),
                            static_cast<std::uint8_t>(nextRootPitch), velocity});
    }

    template <typename Emit>
    static void compPickup(const CompChord& nextVoicing, double barEnd, std::uint8_t velocity, Emit&& emit)
    {
        for (const int pitch : nextVoicing)
            emit(TransitionNote{barEnd - kPickupLead, static_cast<float>(kPickupLead + kLastBeat),
                                static_cast<std::uint8_t>(pitch), velocity});
    }

    template <typename Pitches, typename Emit>
    static void cadenceChord(const Pitches& pitches, double barStart, double beatsPerBar, std::uint8_t velocity,
                             Emit&& emit)
    {
        for (const int pitch : pitches)
            emit(TransitionNote{barStart, static_cast<float>(beatsPerBar), static_cast<std::uint8_t>(pitch), velocity});
    }

    template <typename Emit>
    static void cadenceDrums(double barStart, Emit&& emit)
    {
        emit(TransitionNote{barStart, DrumEngine::kHitLength, GmDrum::kKick, DrumEngine::kCrashVelocity});
        emit(TransitionNote{barStart, DrumEngine::kHitLength, GmDrum::kCrash, DrumEngine::kCrashVelocity});
    }
};
}
