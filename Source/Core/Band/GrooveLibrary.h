#pragma once

#include <cstdint>

#include "Core/FixedVector.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class DrumGroove : std::uint8_t
{
    Swing,
    JazzBrushes,
    Bossa,
    Samba,
    Funk,
    Pop,
    Rock,
    HalfTime,
    Shuffle,
    Ballad,
    LoFi,
    AmbientPulse,
    FollowStyle
};

inline constexpr int kDrumGrooveCount = 13;

namespace GmDrum
{
inline constexpr std::uint8_t kAcousticKick = 35;
inline constexpr std::uint8_t kKick = 36;
inline constexpr std::uint8_t kSideStick = 37;
inline constexpr std::uint8_t kSnare = 38;
inline constexpr std::uint8_t kClap = 39;
inline constexpr std::uint8_t kElectricSnare = 40;
inline constexpr std::uint8_t kLowFloorTom = 41;
inline constexpr std::uint8_t kClosedHat = 42;
inline constexpr std::uint8_t kHighFloorTom = 43;
inline constexpr std::uint8_t kPedalHat = 44;
inline constexpr std::uint8_t kLowTom = 45;
inline constexpr std::uint8_t kOpenHat = 46;
inline constexpr std::uint8_t kLowMidTom = 47;
inline constexpr std::uint8_t kHighMidTom = 48;
inline constexpr std::uint8_t kCrash = 49;
inline constexpr std::uint8_t kHighTom = 50;
inline constexpr std::uint8_t kRide = 51;
inline constexpr std::uint8_t kChinese = 52;
inline constexpr std::uint8_t kRideBell = 53;
inline constexpr std::uint8_t kSplash = 55;
inline constexpr std::uint8_t kSecondCrash = 57;
inline constexpr std::uint8_t kSecondRide = 59;
inline constexpr std::uint8_t kCabasa = 69;
inline constexpr std::uint8_t kShaker = 70;
}

struct GrooveHit
{
    int tick = 0;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    float threshold = 0.0f;
};

inline constexpr int kMaxGrooveHits = 96;
using GrooveBar = FixedVector<GrooveHit, kMaxGrooveHits>;

class GrooveLibrary
{
public:
    static constexpr int kTicksPerQuarter = 12;
    static constexpr int kTicksPerEighth = kTicksPerQuarter / 2;
    static constexpr int kTicksPerSixteenth = kTicksPerQuarter / 4;
    static constexpr int kSwungOffbeatTick = 8;

    static DrumGroove resolve(DrumGroove groove, ImprovStyle followed) noexcept;
    static int ticksPerBar(const Meter& meter) noexcept;
    static void bar(DrumGroove groove, const Meter& meter, GrooveBar& output) noexcept;
};
}
