#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

#include "Core/Band/GrooveLibrary.h"
#include "Core/FixedVector.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct DrumSettings
{
    static constexpr int kDefaultFillBars = 8;
    static constexpr float kDefaultComplexity = 0.5f;

    DrumGroove groove = DrumGroove::FollowStyle;
    ImprovStyle followed = ImprovStyle::Bebop;
    int fillBars = kDefaultFillBars;
    float complexity = kDefaultComplexity;
    Meter meter{};
    std::uint64_t seed = 1;

    friend bool operator==(const DrumSettings&, const DrumSettings&) = default;
};

struct DrumNote
{
    double ppq = 0.0;
    float length = 0.0f;
    std::uint8_t pitch = 0;
    std::uint8_t velocity = 0;
};

inline constexpr int kMaxDrumNotesPerBar = kMaxGrooveHits + 32;
using DrumBar = FixedVector<DrumNote, kMaxDrumNotesPerBar>;

class DrumEngine
{
public:
    static constexpr float kHitLength = 0.25f;
    static constexpr std::uint8_t kCrashVelocity = 112;

    static bool isFillBar(const DrumSettings& settings, std::int64_t bar) noexcept;
    static bool followsFill(const DrumSettings& settings, std::int64_t bar) noexcept;
    static double fillStart(const DrumSettings& settings) noexcept;
    static void planBar(const DrumSettings& settings, std::int64_t bar, DrumBar& output) noexcept;

    template <typename Emit>
    static void generate(const DrumSettings& settings, double start, double end, Emit&& emit) noexcept
    {
        if (!(end > start))
            return;
        const std::int64_t first = settings.meter.barIndex(start);
        const std::int64_t last =
            settings.meter.barIndex(std::nextafter(end, -std::numeric_limits<double>::infinity()));
        DrumBar notes;
        for (std::int64_t bar = first; bar <= last; ++bar)
        {
            notes.clear();
            planBar(settings, bar, notes);
            for (const DrumNote& note : notes)
                if (note.ppq >= start && note.ppq < end)
                    emit(note);
        }
    }
};
}
