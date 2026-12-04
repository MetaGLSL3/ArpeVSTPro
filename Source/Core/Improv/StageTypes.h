#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Performance/Grid.h"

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
    float beats = 0.0f;
};

struct StageTiming
{
    double samplesPerQuarter = 24000.0;
    double sampleRate = 48000.0;
    std::int64_t anchorSample = 0;
    double anchorPpq = 0.0;
};

inline constexpr int kMaxStageEvents = 512;
inline constexpr std::uint8_t kRankNoteOff = 1;
inline constexpr std::uint8_t kRankReset = 2;
inline constexpr std::uint8_t kRankNoteOn = 3;
inline constexpr std::uint8_t kRankExpression = 4;

using StageEvents = FixedVector<ExpressionEvent, kMaxStageEvents>;

inline constexpr int kMidiNoteCount = 128;
inline constexpr double kSwingDivisor = 3.0;
inline constexpr double kOffbeat = 0.5;

inline double swingWarp(double ppq, double swing) noexcept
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
}
