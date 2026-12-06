#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

#include "Core/Band/DrumKit.h"
#include "Core/Band/GrooveLibrary.h"
#include "Core/FixedVector.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Song/BarContext.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class FillStyle : std::uint8_t
{
    Auto,
    Minimal,
    Standard,
    Busy
};

inline constexpr int kFillStyleCount = 4;

struct DrumSettings
{
    static constexpr int kDefaultFillBars = 8;
    static constexpr float kDefaultComplexity = 0.5f;
    static constexpr float kDefaultHumanize = 0.3f;
    static constexpr float kDefaultVariation = 0.5f;
    static constexpr double kDefaultBpm = 120.0;
    static constexpr float kDefaultLockBass = 0.6f;
    static constexpr float kDefaultGhost = 0.4f;
    static constexpr float kDefaultOpenHat = 0.25f;

    DrumGroove groove = DrumGroove::FollowStyle;
    ImprovStyle followed = ImprovStyle::Bebop;
    int fillBars = kDefaultFillBars;
    float complexity = kDefaultComplexity;
    Meter meter{};
    std::uint64_t seed = 1;
    float feelMs = 0.0f;
    float humanize = kDefaultHumanize;
    float variation = kDefaultVariation;
    double swing = 0.0;
    double bpm = kDefaultBpm;
    bool songAware = true;
    float lockBass = kDefaultLockBass;
    float ghost = kDefaultGhost;
    float openHat = kDefaultOpenHat;
    FillStyle fillStyle = FillStyle::Auto;

    friend bool operator==(const DrumSettings&, const DrumSettings&) = default;
};

struct DrumNote
{
    double ppq = 0.0;
    float length = 0.0f;
    std::uint8_t pitch = 0;
    std::uint8_t velocity = 0;
    float offsetMs = 0.0f;
    bool anchor = false;
};

struct DrumAttackMaps
{
    const AttackMap* bass = nullptr;
    const AttackMap* comp = nullptr;
};

inline constexpr int kMaxDrumNotesPerBar = kMaxKitHits;
using DrumBar = FixedVector<DrumNote, kMaxDrumNotesPerBar>;

class DrumEngine
{
public:
    static constexpr float kHitLength = 0.25f;
    static constexpr std::uint8_t kCrashVelocity = 112;

    static bool isFillBar(const DrumSettings& settings, std::int64_t bar) noexcept;
    static bool followsFill(const DrumSettings& settings, std::int64_t bar) noexcept;
    static double fillStart(const DrumSettings& settings) noexcept;
    static constexpr float kIntensityComplexity = 0.5f;

    static void planBar(const DrumSettings& settings, std::int64_t bar, DrumBar& output) noexcept;
    static void planBar(const DrumSettings& settings, const BarContext& context, const DrumAttackMaps& maps,
                        std::int64_t bar, DrumBar& output) noexcept;
    static bool planKit(const DrumSettings& settings, const BarContext& context, const DrumAttackMaps& maps,
                        std::int64_t bar, KitBar& output) noexcept;
    static void toNotes(const DrumSettings& settings, const BarContext& context, std::int64_t bar, const KitBar& kit,
                        DrumBar& output) noexcept;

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
