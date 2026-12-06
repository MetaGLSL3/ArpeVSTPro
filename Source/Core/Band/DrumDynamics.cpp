#include "Core/Band/DrumDynamics.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Core/Band/GrooveLibrary.h"
#include "Core/Random.h"

namespace arpe
{
namespace
{
constexpr std::uint64_t kVelocityStream = 0x56454c;
constexpr std::uint64_t kTimingStream = 0x54494d;
constexpr int kLimbShift = 32;
constexpr double kGhostBase = 8.0;
constexpr double kNormalBase = 46.0;
constexpr double kAccentBase = 84.0;
constexpr double kCrashBase = 96.0;
constexpr VelocityRange kGhostVelocities{22, 42};
constexpr VelocityRange kNormalVelocities{60, 95};
constexpr VelocityRange kAccentVelocities{100, 118};
constexpr VelocityRange kCrashVelocities{108, 120};
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr double kSecondsPerMinute = 60.0;
constexpr int kMinimumFlamTicks = 1;
constexpr int kBeatsPerBackBeatPair = 2;
constexpr int kTicksPerEighth = DrumKit::kTicksPerQuarter / 2;
constexpr int kTicksPerSixteenth = DrumKit::kTicksPerQuarter / 4;

double centredDraw(std::uint64_t seed, std::int64_t bar, int tick, DrumLimb limb, std::uint64_t stream) noexcept
{
    const auto key = (static_cast<std::uint64_t>(limb) << kLimbShift) | static_cast<std::uint32_t>(tick);
    Random random{Random::mix(seed ^ stream, static_cast<std::uint64_t>(bar), key)};
    return 2.0 * static_cast<double>(random.nextFloat()) - 1.0;
}

double baseOf(VelocityClass type) noexcept
{
    switch (type)
    {
    case VelocityClass::Ghost:
        return kGhostBase;
    case VelocityClass::Normal:
        return kNormalBase;
    case VelocityClass::Accent:
        return kAccentBase;
    case VelocityClass::SectionCrash:
        break;
    }
    return kCrashBase;
}
}

VelocityClass DrumDynamics::classOf(int grooveVelocity) noexcept
{
    if (grooveVelocity <= kGhostSourceCeiling)
        return VelocityClass::Ghost;
    if (grooveVelocity >= kAccentSourceFloor)
        return VelocityClass::Accent;
    return VelocityClass::Normal;
}

VelocityRange DrumDynamics::rangeOf(VelocityClass type) noexcept
{
    switch (type)
    {
    case VelocityClass::Ghost:
        return kGhostVelocities;
    case VelocityClass::Normal:
        return kNormalVelocities;
    case VelocityClass::Accent:
        return kAccentVelocities;
    case VelocityClass::SectionCrash:
        break;
    }
    return kCrashVelocities;
}

int DrumDynamics::velocity(VelocityClass type, double weight, float intensity, std::uint64_t seed, std::int64_t bar,
                           int tick, DrumLimb limb, float humanize) noexcept
{
    const double humanizeOffset = centredDraw(seed, bar, tick, limb, kVelocityStream) * kHumanizeVelocity *
                                  std::clamp(static_cast<double>(humanize), 0.0, 1.0);
    const double raw = baseOf(type) + weight * kAccentRange +
                       (static_cast<double>(intensity) - kIntensityCentre) * kIntensityRange + humanizeOffset;
    const auto range = rangeOf(type);
    return std::clamp(static_cast<int>(std::lround(raw)), range.low, range.high);
}

int DrumDynamics::flamGraceTick(int tick, double bpm) noexcept
{
    const double ticksPerMillisecond = bpm / kSecondsPerMinute * DrumKit::kTicksPerQuarter / kMillisecondsPerSecond;
    const int lead =
        std::max(kMinimumFlamTicks, static_cast<int>(std::lround(kFlamMilliseconds * ticksPerMillisecond)));
    return std::max(0, tick - lead);
}

bool DrumDynamics::addFlam(KitBar& bar, std::size_t index, double bpm) noexcept
{
    if (index >= bar.size())
        return false;
    KitHit grace = bar[index];
    grace.tick = flamGraceTick(bar[index].tick, bpm);
    grace.velocity = static_cast<std::uint8_t>(std::max(1, bar[index].velocity - kFlamVelocityDrop));
    grace.anchor = false;
    grace.flam = false;
    grace.limb = bar[index].limb == DrumLimb::LeftHand ? DrumLimb::RightHand : DrumLimb::LeftHand;
    for (const auto& other : bar)
        if (other.limb == grace.limb && std::abs(other.tick - grace.tick) < DrumKit::kSameHandGap)
            return false;
    return bar.push_back(grace);
}

bool DrumDynamics::isBackBeat(std::uint8_t note, int tick) noexcept
{
    if (!DrumKit::isSnareFamily(note) || tick % DrumKit::kTicksPerQuarter != 0)
        return false;
    return (tick / DrumKit::kTicksPerQuarter) % kBeatsPerBackBeatPair == 1;
}

double DrumDynamics::timingOffsetMs(std::uint8_t note, DrumLimb limb, int tick, std::uint64_t seed, std::int64_t bar,
                                    float feelMs, float humanize) noexcept
{
    const double feel = isBackBeat(note, tick) ? static_cast<double>(feelMs) : 0.0;
    const double reach = DrumKit::isFoot(limb) ? kFootOffsetMs : kHandOffsetMs;
    const double amount = std::clamp(static_cast<double>(humanize), 0.0, 1.0);
    if (amount <= 0.0)
        return feel;
    return feel + centredDraw(seed, bar, tick, limb, kTimingStream) * reach * amount;
}

double DrumDynamics::swingBeats(std::uint8_t note, int tick, double swing) noexcept
{
    if (note != GmDrum::kClosedHat && note != GmDrum::kOpenHat)
        return 0.0;
    const double amount = std::clamp(swing, 0.0, kMaximumSwing);
    const bool offEighth = tick % DrumKit::kTicksPerQuarter == kTicksPerEighth;
    const bool offSixteenth = tick % kTicksPerEighth == kTicksPerSixteenth;
    const double eighthBeats = 0.5;
    const double sixteenthBeats = 0.25;
    if (offEighth)
        return amount * eighthBeats / kSwingDivisor;
    if (offSixteenth)
        return amount * sixteenthBeats / kSwingDivisor;
    return 0.0;
}
}
