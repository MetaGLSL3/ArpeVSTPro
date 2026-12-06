#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

#include "Core/FixedVector.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class BassStyle : std::uint8_t
{
    Walking,
    TwoFeel,
    RootEighths,
    Bossa,
    Tumbao,
    Funk,
    Pedal,
    FollowStyle
};

inline constexpr int kBassStyleCount = 8;

struct BassSettings
{
    static constexpr int kDefaultLow = 28;
    static constexpr int kDefaultHigh = 55;

    BassStyle style = BassStyle::FollowStyle;
    ImprovStyle followed = ImprovStyle::Bebop;
    int low = kDefaultLow;
    int high = kDefaultHigh;
    Meter meter{};
    std::uint64_t seed = 1;
    float intensity = 0.5f;
    bool sectionAware = false;

    friend bool operator==(const BassSettings&, const BassSettings&) = default;
};

struct BassNote
{
    double ppq = 0.0;
    float length = 0.0f;
    std::uint8_t pitch = 0;
    std::uint8_t velocity = 0;
};

inline constexpr int kMaxBassNotesPerBar = 64;
using BassBar = FixedVector<BassNote, kMaxBassNotesPerBar>;

class BassEngine
{
public:
    static constexpr int kAccentVelocity = 104;
    static constexpr int kBeatVelocity = 92;
    static constexpr int kGhostVelocity = 44;
    static constexpr int kMinimumSpan = 12;

    static BassStyle resolve(BassStyle style, ImprovStyle followed) noexcept;
    static void normalizeRange(int& low, int& high) noexcept;
    static void planBar(const BassSettings& settings, const AnalyzedProgression& source, std::int64_t bar,
                        BassBar& output) noexcept;

    template <typename Emit>
    static void generate(const BassSettings& settings, const AnalyzedProgression& source, double start, double end,
                         Emit&& emit) noexcept
    {
        if (!(end > start) || source.progression.slots.size() == 0)
            return;
        const std::int64_t first = settings.meter.barIndex(start);
        const std::int64_t last =
            settings.meter.barIndex(std::nextafter(end, -std::numeric_limits<double>::infinity()));
        BassBar notes;
        for (std::int64_t bar = first; bar <= last; ++bar)
        {
            notes.clear();
            planBar(settings, source, bar, notes);
            for (const BassNote& note : notes)
                if (note.ppq >= start && note.ppq < end)
                    emit(note);
        }
    }
};
}
