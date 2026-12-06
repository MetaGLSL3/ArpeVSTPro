#include "Core/Band/FillPlanner.h"

#include <algorithm>
#include <array>

#include "Core/Band/GrooveLibrary.h"
#include "Core/Random.h"

namespace arpe
{
namespace
{
using namespace GmDrum;

constexpr std::uint64_t kFillStream = 0x46494c4c32;
constexpr float kVariantChance = 0.5f;
constexpr std::uint8_t kFillKickVelocity = 96;
constexpr std::uint8_t kFlamVelocity = 96;
constexpr int kShortFillTicks = DrumKit::kTicksPerQuarter;
constexpr int kHalfFillTicks = 2 * DrumKit::kTicksPerQuarter;
constexpr int kBuildLastStagePulse = FillPlanner::kThirtySecondTicks;
constexpr std::array<std::uint8_t, 5> kDescent{kSnare, kHighTom, kLowMidTom, kLowTom, kHighFloorTom};
constexpr std::array<std::uint8_t, 8> kCascade{kHighTom, kHighTom, kHighMidTom,   kLowMidTom,
                                               kLowTom,  kLowTom,  kHighFloorTom, kLowFloorTom};
constexpr std::array<std::uint8_t, 4> kQuarterToms{kHighTom, kHighMidTom, kLowTom, kHighFloorTom};

KitHit fillHit(int tick, std::uint8_t note, int velocity) noexcept
{
    KitHit hit;
    hit.tick = tick;
    hit.note = note;
    hit.velocity = static_cast<std::uint8_t>(velocity);
    hit.limb = DrumKit::limbOf(note);
    hit.lengthTicks = DrumKit::kDefaultLengthTicks;
    hit.core = false;
    hit.literal = true;
    return hit;
}

int rampVelocity(int step, int steps) noexcept
{
    if (steps <= 1)
        return FillPlanner::kFillLastVelocity;
    return FillPlanner::kFillFirstVelocity +
           (FillPlanner::kFillLastVelocity - FillPlanner::kFillFirstVelocity) * step / (steps - 1);
}

void addDescent(KitBar& kit, int start, int barTicks, bool tomsOnly) noexcept
{
    const int steps = (barTicks - start) / FillPlanner::kSixteenthTicks;
    const int voices = tomsOnly ? static_cast<int>(kCascade.size()) : static_cast<int>(kDescent.size());
    for (int step = 0; step < steps; ++step)
    {
        const auto voice = static_cast<std::size_t>(std::min(voices - 1, step * voices / std::max(1, steps)));
        const std::uint8_t note = tomsOnly ? kCascade[voice] : kDescent[voice];
        kit.push_back(fillHit(start + step * FillPlanner::kSixteenthTicks, note, rampVelocity(step, steps)));
    }
}

int stagePulse(int global, int span) noexcept
{
    const double progress = static_cast<double>(global) / static_cast<double>(span);
    if (progress < FillPlanner::kEighthStageEnd)
        return FillPlanner::kEighthTicks;
    if (progress < FillPlanner::kSixteenthStageEnd)
        return FillPlanner::kSixteenthTicks;
    return kBuildLastStagePulse;
}

void addBuild(KitBar& kit, const BarContext& context, int barTicks) noexcept
{
    const int total = std::max<int>(1, context.transitionBars);
    const int index = total - std::max<int>(1, context.transitionBarsLeft);
    const int span = total * barTicks;
    const int last = span - FillPlanner::kSixteenthTicks;
    const int barFirst = index * barTicks;
    for (int global = 0; global <= last; global += stagePulse(global, span))
    {
        if (global < barFirst || global >= barFirst + barTicks)
            continue;
        const int velocity = FillPlanner::kBuildFirstVelocity +
                             (FillPlanner::kBuildLastVelocity - FillPlanner::kBuildFirstVelocity) * global / last;
        kit.push_back(fillHit(global - barFirst, kSnare, velocity));
    }
}

template <typename Keep> void keepIf(KitBar& kit, Keep&& keep) noexcept
{
    KitBar kept;
    for (const auto& hit : kit)
        if (keep(hit))
            kept.push_back(hit);
    kit = kept;
}
}

bool FillPlanner::isFill(FillKind kind) noexcept
{
    return kind != FillKind::None && kind != FillKind::StopTime;
}

FillKind FillPlanner::upgrade(FillKind kind) noexcept
{
    switch (kind)
    {
    case FillKind::ShortSnare:
        return FillKind::QuarterFill;
    case FillKind::QuarterFill:
        return FillKind::FlamBreak;
    case FillKind::FlamBreak:
        return FillKind::HalfBar;
    case FillKind::HalfBar:
        return FillKind::TomCascade;
    case FillKind::TomCascade:
    case FillKind::FullBar:
        return FillKind::FullBar;
    case FillKind::None:
    case FillKind::SnareBuild:
    case FillKind::StopTime:
        break;
    }
    return kind;
}

FillKind FillPlanner::kindOf(const BarContext& context, FillStyle style, std::uint64_t seed, std::int64_t bar) noexcept
{
    FillKind kind = FillKind::None;
    switch (context.drumTransition)
    {
    case DrumTransition::LightFill:
    case DrumTransition::ShortFill:
        kind = FillKind::ShortSnare;
        break;
    case DrumTransition::HalfBarFill:
        kind = FillKind::HalfBar;
        break;
    case DrumTransition::FullBarFill:
        kind = FillKind::FullBar;
        break;
    case DrumTransition::SnareBuild:
        kind = FillKind::SnareBuild;
        break;
    case DrumTransition::StopTime:
        kind = FillKind::StopTime;
        break;
    case DrumTransition::None:
    case DrumTransition::KickCrash:
        break;
    }

    const bool lastBar = context.transitionBarsLeft <= 1;
    Random random{Random::mix(seed, static_cast<std::uint64_t>(std::max<std::int64_t>(0, bar)), kFillStream)};
    const bool variant = random.nextFloat() >= kVariantChance;
    switch (style)
    {
    case FillStyle::Auto:
        break;
    case FillStyle::Minimal:
        if (kind == FillKind::SnareBuild)
            kind = lastBar ? FillKind::ShortSnare : FillKind::None;
        else if (kind == FillKind::HalfBar || kind == FillKind::FullBar)
            kind = FillKind::ShortSnare;
        break;
    case FillStyle::Standard:
        if (kind == FillKind::ShortSnare && variant)
            kind = FillKind::QuarterFill;
        else if (kind == FillKind::HalfBar && variant)
            kind = FillKind::TomCascade;
        break;
    case FillStyle::Busy:
        kind = upgrade(kind);
        break;
    }
    return kind;
}

int FillPlanner::lengthTicks(FillKind kind, int barTicks) noexcept
{
    switch (kind)
    {
    case FillKind::None:
        return 0;
    case FillKind::ShortSnare:
    case FillKind::QuarterFill:
    case FillKind::StopTime:
    case FillKind::FlamBreak:
        return std::min(kShortFillTicks, barTicks);
    case FillKind::HalfBar:
    case FillKind::TomCascade:
        return std::min(kHalfFillTicks, barTicks);
    case FillKind::FullBar:
    case FillKind::SnareBuild:
        break;
    }
    return barTicks;
}

int FillPlanner::startTick(FillKind kind, int barTicks) noexcept
{
    return barTicks - lengthTicks(kind, barTicks);
}

int FillPlanner::lastHitTick(int barTicks) noexcept
{
    return barTicks - kSixteenthTicks;
}

void FillPlanner::apply(FillKind kind, const BarContext& context, int barTicks, KitBar& kit) noexcept
{
    if (kind == FillKind::None)
        return;
    const int start = startTick(kind, barTicks);
    keepIf(kit, [&](const KitHit& hit) { return hit.tick < start || (kind == FillKind::SnareBuild && hit.tick == 0); });
    if (kind == FillKind::SnareBuild)
    {
        addBuild(kit, context, barTicks);
        return;
    }
    if (kind == FillKind::StopTime)
        return;
    if (!std::any_of(kit.begin(), kit.end(), [&](const KitHit& hit) {
            return hit.tick == start && (hit.note == kKick || hit.note == kAcousticKick);
        }))
        kit.push_back(fillHit(start, kKick, kFillKickVelocity));

    switch (kind)
    {
    case FillKind::ShortSnare:
        kit.push_back(fillHit(barTicks - 2 * kSixteenthTicks, kSnare, kFillFirstVelocity + 8));
        kit.push_back(fillHit(lastHitTick(barTicks), kSnare, kFillLastVelocity - 8));
        break;
    case FillKind::QuarterFill:
        for (std::size_t step = 0; step < kQuarterToms.size(); ++step)
            kit.push_back(fillHit(start + static_cast<int>(step) * kSixteenthTicks, kQuarterToms[step],
                                  rampVelocity(static_cast<int>(step), static_cast<int>(kQuarterToms.size()))));
        break;
    case FillKind::FlamBreak:
        for (const int offset : {0, kEighthTicks, kEighthTicks + kSixteenthTicks})
        {
            auto hit = fillHit(start + offset, kSnare, kFlamVelocity);
            hit.flam = true;
            kit.push_back(hit);
        }
        break;
    case FillKind::HalfBar:
    case FillKind::FullBar:
        addDescent(kit, start, barTicks, false);
        break;
    case FillKind::TomCascade:
        addDescent(kit, start, barTicks, true);
        break;
    case FillKind::None:
    case FillKind::SnareBuild:
    case FillKind::StopTime:
        break;
    }
}
}
