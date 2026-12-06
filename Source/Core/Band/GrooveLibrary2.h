#pragma once

#include <cstdint>

#include "Core/Band/DrumKit.h"
#include "Core/Band/GrooveLibrary.h"
#include "Core/FixedVector.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class GrooveTemplate : std::uint8_t
{
    A,
    B,
    C,
    D,
    V1,
    V2,
    V3,
    V4
};

inline constexpr int kGrooveTemplateCount = 8;

namespace GrooveFlag
{
inline constexpr std::uint8_t kGhost = 1;
inline constexpr std::uint8_t kAccent = 2;
inline constexpr std::uint8_t kFlam = 4;
inline constexpr std::uint8_t kOpenHat = 8;
inline constexpr std::uint8_t kChoke = 16;
inline constexpr std::uint8_t kRim = 32;
}

struct GrooveHit2
{
    std::int16_t tick = 0;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    float threshold = 0.0f;
    DrumLimb limb = DrumLimb::RightHand;
    std::uint8_t flags = 0;
};

inline constexpr int kMaxGrooveTick = 575;
inline constexpr int kMaxGrooveHits2 = 160;
using GrooveBar2 = FixedVector<GrooveHit2, kMaxGrooveHits2>;

struct GrooveSelection
{
    GrooveTemplate base;
    int variation;

    friend bool operator==(const GrooveSelection&, const GrooveSelection&) = default;
};

struct SelectionRequest
{
    SectionType section;
    int barInSection;
    int barsInSection;
    std::int64_t bar;
    float complexity;
    float variation;
    std::uint64_t seed;
};

class GrooveLibrary2
{
public:
    static constexpr int kTicksPerQuarter = DrumKit::kTicksPerQuarter;
    static constexpr int kTicksPerEighth = kTicksPerQuarter / 2;
    static constexpr int kTicksPerSixteenth = kTicksPerQuarter / 4;
    static constexpr int kTicksPerTripletEighth = kTicksPerQuarter / 3;
    static constexpr int kTicksPerThirtySecond = kTicksPerQuarter / 8;
    static constexpr int kLegacyScale = kTicksPerQuarter / GrooveLibrary::kTicksPerQuarter;
    static constexpr int kPhraseBars = 4;
    static constexpr int kMaximumVariation = 4;
    static constexpr float kVariationFloor = 0.5f;
    static constexpr float kRepeatFreeComplexity = 0.5f;
    static constexpr float kFillComplexity = 0.25f;
    static constexpr int kPreChorusFillBars = 2;

    static DrumGroove resolve(DrumGroove groove, ImprovStyle followed) noexcept;
    static int ticksPerBar(const Meter& meter) noexcept;
    static void convert(const GrooveBar& legacy, float complexity, KitBar& output) noexcept;

    static void bar(DrumGroove groove, const Meter& meter, GrooveTemplate type, int barInPhrase,
                    GrooveBar2& output) noexcept;
    static void varied(const GrooveBar2& base, int variation, int barTicks, bool preFill, GrooveBar2& output) noexcept;
    static void enabled(const GrooveBar2& source, float complexity, GrooveBar2& output) noexcept;
    static void toKit(const GrooveBar2& source, KitBar& output) noexcept;
    static GrooveSelection select(const SelectionRequest& request) noexcept;
    static void selected(DrumGroove groove, const Meter& meter, const GrooveSelection& selection, int barInPhrase,
                         GrooveBar2& output) noexcept;
};
}
