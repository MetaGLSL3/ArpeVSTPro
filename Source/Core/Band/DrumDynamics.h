#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Band/DrumKit.h"

namespace arpe
{
enum class VelocityClass : std::uint8_t
{
    Ghost,
    Normal,
    Accent,
    SectionCrash
};

struct VelocityRange
{
    int low;
    int high;
};

class DrumDynamics
{
public:
    static constexpr double kAccentRange = 28.0;
    static constexpr double kIntensityRange = 36.0;
    static constexpr double kIntensityCentre = 0.5;
    static constexpr double kHumanizeVelocity = 4.0;
    static constexpr int kGhostSourceCeiling = 44;
    static constexpr int kAccentSourceFloor = 100;
    static constexpr double kFlamMilliseconds = 18.0;
    static constexpr int kFlamVelocityDrop = 30;
    static constexpr double kHandOffsetMs = 6.0;
    static constexpr double kFootOffsetMs = 4.0;
    static constexpr double kSwingDivisor = 3.0;
    static constexpr double kMaximumSwing = 0.75;

    static VelocityClass classOf(int grooveVelocity) noexcept;
    static VelocityRange rangeOf(VelocityClass type) noexcept;
    static int velocity(VelocityClass type, double weight, float intensity, std::uint64_t seed, std::int64_t bar,
                        int tick, DrumLimb limb, float humanize) noexcept;

    static int flamGraceTick(int tick, double bpm) noexcept;
    static bool addFlam(KitBar& bar, std::size_t index, double bpm) noexcept;

    static bool isBackBeat(std::uint8_t note, int tick) noexcept;
    static double timingOffsetMs(std::uint8_t note, DrumLimb limb, int tick, std::uint64_t seed, std::int64_t bar,
                                 float feelMs, float humanize) noexcept;
    static double swingBeats(std::uint8_t note, int tick, double swing) noexcept;
};
}
