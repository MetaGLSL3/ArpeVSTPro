#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Performance/Grid.h"

namespace arpe
{
inline constexpr int kTicksPerBeat = 12;
inline constexpr int kMaxCellOnsets = 8;
inline constexpr int kMaxRhythmStyles = 8;

namespace RhythmStyleBit
{
inline constexpr std::uint16_t swing = 1u << 0;
inline constexpr std::uint16_t bebop = 1u << 1;
inline constexpr std::uint16_t latin = 1u << 2;
inline constexpr std::uint16_t funk = 1u << 3;
inline constexpr std::uint16_t ballad = 1u << 4;
inline constexpr std::uint16_t pop = 1u << 5;
inline constexpr std::uint16_t modal = 1u << 6;
inline constexpr std::uint16_t ambient = 1u << 7;
inline constexpr std::uint16_t all = 0xFFu;
}

struct RhythmOnset
{
    std::uint8_t tick = 0;
    std::uint8_t duration = 0;
    bool accent = false;
    bool tieOver = false;
};

struct RhythmCell
{
    std::uint8_t span = 1;
    std::uint8_t onsetCount = 0;
    std::array<RhythmOnset, kMaxCellOnsets> onsets{};
    float density = 0.0f;
    float syncopation = 0.0f;
    std::uint8_t subdivision = kTicksPerBeat;
    std::uint16_t styleMask = RhythmStyleBit::all;
};

struct RhythmStyle
{
    std::uint16_t allowedMask = RhythmStyleBit::all;
    std::array<float, kMaxRhythmStyles> weights{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

    friend bool operator==(const RhythmStyle&, const RhythmStyle&) = default;
};

struct RhythmRequest
{
    double density = 2.0;
    double syncopation = 0.5;
    float variety = 0.5f;
    GridRate rate = GridRate::Sixteenth;
    RhythmStyle style{};
    int previousCell = -1;
    std::uint64_t seed = 1;
    std::int64_t phraseIndex = 0;
    std::int64_t beatIndex = 0;
};

class RhythmVocabulary
{
public:
    static constexpr double kDensityScale = 0.5;
    static constexpr double kSyncopationScale = 0.4;
    static constexpr double kContinuityBase = 1.0;
    static constexpr double kContinuityRange = 1.0;
    static constexpr double kMinimumSyncopationPerOnset = 0.2;
    static constexpr double kSyncopationPerOnsetRange = 0.8;
    static constexpr double kMaximumOnsetsPerBeat = 4.0;
    static constexpr int kRestCell = 1;

    static int cellCount() noexcept;
    static const RhythmCell& cell(int index) noexcept;
    static bool fitsRate(const RhythmCell& candidate, GridRate rate) noexcept;
    static bool isContinuation(const RhythmCell& previous, const RhythmCell& candidate, int previousIndex,
                               int candidateIndex) noexcept;
    static double targetDensity(double densityFraction, double intensityFactor, double contourFactor) noexcept;
    static double syncopationTarget(double syncopationFraction, double density) noexcept;
    static int choose(const RhythmRequest& request) noexcept;
};

class RhythmSequencer
{
public:
    static constexpr double kCorrectionGain = 0.6;
    static constexpr double kMaximumTarget = 4.5;

    void begin() noexcept;
    int next(RhythmRequest request) noexcept;

private:
    double beats = 0.0;
    double onsets = 0.0;
    int previous = -1;
};
}
