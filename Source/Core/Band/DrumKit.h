#pragma once

#include <cstdint>

#include "Core/FixedVector.h"

namespace arpe
{
enum class DrumLimb : std::uint8_t
{
    RightHand,
    LeftHand,
    RightFoot,
    LeftFoot
};

inline constexpr int kDrumLimbCount = 4;

enum class HatState : std::uint8_t
{
    Closed,
    HalfOpen,
    Open
};

struct KitHit
{
    int tick = 0;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    DrumLimb limb = DrumLimb::RightHand;
    bool anchor = false;
    bool protectedHit = false;
    bool flam = false;
    bool core = true;
    bool literal = false;
    int lengthTicks = 0;
};

inline constexpr int kMaxKitHits = 192;
using KitBar = FixedVector<KitHit, kMaxKitHits>;

class DrumKit
{
public:
    static constexpr int kTicksPerQuarter = 48;
    static constexpr int kSameHandGap = 6;
    static constexpr int kSameFootGap = 12;
    static constexpr int kMaximumHandHits = 2;
    static constexpr int kHatCloseWindow = 24;
    static constexpr int kFillOpenHatGuard = 12;
    static constexpr int kHalfOpenTicks = 12;
    static constexpr int kDefaultLengthTicks = 12;

    static bool isFoot(DrumLimb limb) noexcept;
    static bool isTom(std::uint8_t note) noexcept;
    static bool isSnareFamily(std::uint8_t note) noexcept;
    static bool isCymbalAccent(std::uint8_t note) noexcept;
    static bool isTimekeeper(std::uint8_t note) noexcept;
    static bool closesHat(std::uint8_t note) noexcept;
    static DrumLimb limbOf(std::uint8_t note) noexcept;

    static void sortByTick(KitBar& bar) noexcept;
    static void assignLimbs(KitBar& bar) noexcept;
    static bool validate(const KitBar& bar) noexcept;
    static void repair(KitBar& bar) noexcept;
    static void closeHats(KitBar& bar, int barTicks, bool fillBar) noexcept;
    static HatState hatStateAt(const KitBar& bar, int tick) noexcept;
    static bool openHatsClosed(const KitBar& bar, int barTicks, bool fillBar) noexcept;
};
}
