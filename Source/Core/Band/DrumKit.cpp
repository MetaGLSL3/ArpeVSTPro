#include "Core/Band/DrumKit.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <utility>

#include "Core/Band/GrooveLibrary.h"

namespace arpe
{
namespace
{
using namespace GmDrum;

constexpr std::size_t kNoHit = static_cast<std::size_t>(-1);
constexpr int kHatCloseVelocity = 60;

bool isHat(std::uint8_t note) noexcept
{
    return note == kClosedHat || note == kOpenHat;
}

bool removable(const KitHit& hit) noexcept
{
    return !hit.anchor && !hit.protectedHit;
}

bool handBusy(const KitBar& bar, std::size_t upTo, int tick, DrumLimb hand) noexcept
{
    for (std::size_t index = 0; index < upTo; ++index)
        if (bar[index].tick == tick && bar[index].limb == hand)
            return true;
    return false;
}

std::size_t weaker(const KitBar& bar, std::size_t a, std::size_t b) noexcept
{
    const bool canA = removable(bar[a]);
    const bool canB = removable(bar[b]);
    if (canA && canB)
        return bar[a].velocity <= bar[b].velocity ? a : b;
    if (canA)
        return a;
    return canB ? b : kNoHit;
}

std::size_t hatOrRideAt(const KitBar& bar, int tick) noexcept
{
    for (std::size_t index = 0; index < bar.size(); ++index)
        if (bar[index].tick == tick && DrumKit::isTimekeeper(bar[index].note))
            return index;
    return kNoHit;
}

bool hasAt(const KitBar& bar, int tick, bool (*predicate)(std::uint8_t)) noexcept
{
    for (const auto& hit : bar)
        if (hit.tick == tick && predicate(hit.note))
            return true;
    return false;
}

std::size_t cymbalConflict(const KitBar& bar) noexcept
{
    for (const auto& hit : bar)
    {
        if (DrumKit::isCymbalAccent(hit.note))
        {
            const std::size_t found = hatOrRideAt(bar, hit.tick);
            if (found != kNoHit)
                return found;
        }
        if (DrumKit::isTom(hit.note) && hasAt(bar, hit.tick, DrumKit::isSnareFamily))
        {
            for (std::size_t index = 0; index < bar.size(); ++index)
                if (bar[index].tick == hit.tick && isHat(bar[index].note))
                    return index;
        }
    }
    return kNoHit;
}

std::optional<std::pair<std::size_t, std::size_t>> limbConflict(const KitBar& bar) noexcept
{
    for (std::size_t first = 0; first < bar.size(); ++first)
        for (std::size_t second = first + 1; second < bar.size(); ++second)
        {
            const auto& a = bar[first];
            const auto& b = bar[second];
            if (a.limb != b.limb)
                continue;
            const int gap = std::abs(a.tick - b.tick);
            const int minimum = DrumKit::isFoot(a.limb) ? DrumKit::kSameFootGap : DrumKit::kSameHandGap;
            if (gap < minimum)
                return std::pair{first, second};
        }
    return std::nullopt;
}

int nextBeatTick(int tick) noexcept
{
    return (tick / DrumKit::kTicksPerQuarter + 1) * DrumKit::kTicksPerQuarter;
}

std::optional<int> closingTick(const KitBar& bar, std::size_t open, int deadline) noexcept
{
    std::optional<int> found;
    for (const auto& hit : bar)
        if (DrumKit::closesHat(hit.note) && hit.tick > bar[open].tick && hit.tick <= deadline &&
            (!found || hit.tick < *found))
            found = hit.tick;
    return found;
}

void removeAt(KitBar& bar, std::size_t index) noexcept
{
    KitBar kept;
    for (std::size_t other = 0; other < bar.size(); ++other)
        if (other != index)
            kept.push_back(bar[other]);
    bar = kept;
}
}

bool DrumKit::isFoot(DrumLimb limb) noexcept
{
    return limb == DrumLimb::RightFoot || limb == DrumLimb::LeftFoot;
}

bool DrumKit::isTom(std::uint8_t note) noexcept
{
    return note == kLowFloorTom || note == kHighFloorTom || note == kLowTom || note == kLowMidTom ||
           note == kHighMidTom || note == kHighTom;
}

bool DrumKit::isSnareFamily(std::uint8_t note) noexcept
{
    return note == kSideStick || note == kSnare || note == kElectricSnare || note == kClap;
}

bool DrumKit::isCymbalAccent(std::uint8_t note) noexcept
{
    return note == kCrash || note == kSecondCrash || note == kChinese || note == kRideBell;
}

bool DrumKit::isTimekeeper(std::uint8_t note) noexcept
{
    return isHat(note) || note == kRide || note == kSecondRide;
}

bool DrumKit::closesHat(std::uint8_t note) noexcept
{
    return note == kClosedHat || note == kPedalHat;
}

DrumLimb DrumKit::limbOf(std::uint8_t note) noexcept
{
    if (note == kAcousticKick || note == kKick)
        return DrumLimb::RightFoot;
    if (note == kPedalHat)
        return DrumLimb::LeftFoot;
    if (isSnareFamily(note) || isTom(note))
        return DrumLimb::LeftHand;
    return DrumLimb::RightHand;
}

void DrumKit::sortByTick(KitBar& bar) noexcept
{
    std::stable_sort(bar.begin(), bar.end(), [](const KitHit& a, const KitHit& b) { return a.tick < b.tick; });
}

void DrumKit::assignLimbs(KitBar& bar) noexcept
{
    sortByTick(bar);
    for (std::size_t index = 0; index < bar.size(); ++index)
    {
        auto& hit = bar[index];
        hit.limb = limbOf(hit.note);
        if (!isTom(hit.note))
            continue;
        bool leftBusy = false;
        bool rightBusy = false;
        for (std::size_t other = 0; other < bar.size(); ++other)
        {
            if (other == index || bar[other].tick != hit.tick || isTom(bar[other].note))
                continue;
            leftBusy = leftBusy || limbOf(bar[other].note) == DrumLimb::LeftHand;
            rightBusy = rightBusy || limbOf(bar[other].note) == DrumLimb::RightHand;
        }
        leftBusy = leftBusy || handBusy(bar, index, hit.tick, DrumLimb::LeftHand);
        rightBusy = rightBusy || handBusy(bar, index, hit.tick, DrumLimb::RightHand);
        hit.limb = !leftBusy || rightBusy ? DrumLimb::LeftHand : DrumLimb::RightHand;
    }
}

bool DrumKit::validate(const KitBar& bar) noexcept
{
    if (cymbalConflict(bar) != kNoHit || limbConflict(bar))
        return false;
    for (const auto& hit : bar)
    {
        int hands = 0;
        for (const auto& other : bar)
            hands += other.tick == hit.tick && !isFoot(other.limb) ? 1 : 0;
        if (hands > kMaximumHandHits)
            return false;
    }
    return true;
}

void DrumKit::repair(KitBar& bar) noexcept
{
    sortByTick(bar);
    while (true)
    {
        const std::size_t cymbal = cymbalConflict(bar);
        if (cymbal != kNoHit && removable(bar[cymbal]))
        {
            removeAt(bar, cymbal);
            assignLimbs(bar);
            continue;
        }
        const auto pair = limbConflict(bar);
        if (!pair)
            return;
        std::size_t victim = weaker(bar, pair->first, pair->second);
        const bool duplicate =
            bar[pair->first].tick == bar[pair->second].tick && bar[pair->first].note == bar[pair->second].note;
        if (victim == kNoHit && duplicate)
            victim = pair->second;
        if (victim == kNoHit)
            return;
        removeAt(bar, victim);
        assignLimbs(bar);
    }
}

void DrumKit::closeHats(KitBar& bar, int barTicks, bool fillBar) noexcept
{
    sortByTick(bar);
    const std::size_t count = bar.size();
    for (std::size_t index = 0; index < count; ++index)
    {
        if (bar[index].note != kOpenHat)
            continue;
        const int tick = bar[index].tick;
        const int deadline = std::min(tick + kHatCloseWindow, nextBeatTick(tick));
        if (fillBar && tick >= barTicks - kFillOpenHatGuard)
        {
            bar[index].note = kClosedHat;
            continue;
        }
        if (deadline >= barTicks && !closingTick(bar, index, deadline))
        {
            bar[index].lengthTicks = barTicks - tick;
            continue;
        }
        const auto closing = closingTick(bar, index, deadline);
        if (closing)
        {
            bar[index].lengthTicks = *closing - tick;
            continue;
        }
        KitHit pedal;
        pedal.tick = deadline;
        pedal.note = kPedalHat;
        pedal.velocity = kHatCloseVelocity;
        pedal.limb = DrumLimb::LeftFoot;
        pedal.protectedHit = true;
        pedal.lengthTicks = kDefaultLengthTicks;
        bar[index].lengthTicks = deadline - tick;
        bar.push_back(pedal);
    }
    sortByTick(bar);
}

HatState DrumKit::hatStateAt(const KitBar& bar, int tick) noexcept
{
    HatState state = HatState::Closed;
    for (const auto& hit : bar)
    {
        if (hit.tick > tick)
            break;
        if (hit.note == kOpenHat)
            state = hit.lengthTicks > 0 && hit.lengthTicks <= kHalfOpenTicks ? HatState::HalfOpen : HatState::Open;
        else if (closesHat(hit.note))
            state = HatState::Closed;
    }
    return state;
}

bool DrumKit::openHatsClosed(const KitBar& bar, int barTicks, bool fillBar) noexcept
{
    for (std::size_t index = 0; index < bar.size(); ++index)
    {
        if (bar[index].note != kOpenHat)
            continue;
        const int tick = bar[index].tick;
        if (fillBar && tick >= barTicks - kFillOpenHatGuard)
            return false;
        const int deadline = std::min(tick + kHatCloseWindow, nextBeatTick(tick));
        const bool endsAtBarline = deadline >= barTicks && tick + bar[index].lengthTicks <= barTicks;
        if (!closingTick(bar, index, deadline) && !endsAtBarline)
            return false;
    }
    return true;
}
}
