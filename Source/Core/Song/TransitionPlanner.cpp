#include "Core/Song/TransitionPlanner.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace arpe
{
namespace
{
enum class Match : std::uint8_t
{
    Pair,
    AnyInto,
    AnyFrom
};

struct TransitionRule
{
    Match match;
    SectionType from;
    SectionType to;
    TransitionSpec spec;
};

using K = TransitionKind;
using D = DrumTransition;
using S = SectionType;

constexpr int kNoBars = 0;
constexpr int kNoBeats = 0;
constexpr int kOneBeat = 1;
constexpr int kTwoBeats = 2;
constexpr int kOneBar = 1;
constexpr int kTwoBars = 2;

constexpr TransitionSpec kNone{K::None, D::None, kNoBars, kNoBeats, false, false};
constexpr TransitionSpec kShortFill{K::DrumFill, D::ShortFill, kNoBars, kOneBeat, false, false};
constexpr TransitionSpec kHalfBarFill{K::DrumFill, D::HalfBarFill, kNoBars, kTwoBeats, false, false};
constexpr TransitionSpec kCadence{K::Cadence, D::KickCrash, kOneBar, kNoBeats, false, false};

constexpr std::array<TransitionRule, 13> kRules{{
    {Match::Pair, S::Intro, S::Verse, kShortFill},
    {Match::Pair, S::Verse, S::Verse, {K::HardCut, D::LightFill, kNoBars, kOneBeat, false, false}},
    {Match::Pair, S::Verse, S::PreChorus, kNone},
    {Match::Pair, S::Verse, S::Chorus, kHalfBarFill},
    {Match::Pair, S::PreChorus, S::Chorus, {K::SnareBuild, D::SnareBuild, kTwoBars, kNoBeats, false, false}},
    {Match::Pair, S::Chorus, S::Verse, kShortFill},
    {Match::Pair, S::Chorus, S::Bridge, {K::StopTime, D::StopTime, kNoBars, kOneBeat, true, true}},
    {Match::Pair, S::Bridge, S::Chorus, {K::Riser, D::SnareBuild, kTwoBars, kNoBeats, false, false}},
    {Match::Pair, S::Bridge, S::Solo, {K::Pickup, D::None, kNoBars, kOneBeat, false, false}},
    {Match::Pair, S::Solo, S::Chorus, {K::DrumFill, D::FullBarFill, kOneBar, kNoBeats, false, false}},
    {Match::Pair, S::Chorus, S::Outro, kHalfBarFill},
    {Match::AnyInto, S::Intro, S::Breakdown, {K::HardCut, D::None, kNoBars, kOneBeat, true, false}},
    {Match::AnyFrom, S::Breakdown, S::Intro, {K::Riser, D::None, kTwoBars, kNoBeats, false, false}},
}};

bool matches(const TransitionRule& rule, SectionType from, SectionType to) noexcept
{
    switch (rule.match)
    {
    case Match::Pair:
        return rule.from == from && rule.to == to;
    case Match::AnyInto:
        return rule.to == to;
    case Match::AnyFrom:
        return rule.from == from;
    }
    return false;
}

TransitionSpec upgraded(TransitionSpec spec, float intensityJump) noexcept
{
    const bool bigJump =
        std::abs(intensityJump) + TransitionPlanner::kJumpTolerance >= TransitionPlanner::kFillUpgradeJump;
    if (bigJump && spec.drums == DrumTransition::ShortFill)
    {
        spec.drums = DrumTransition::HalfBarFill;
        spec.spanBeats = kTwoBeats;
    }
    return spec;
}

double sectionStartBeat(const SongPlan& plan, std::size_t sectionIndex, double beatsPerBar) noexcept
{
    int bars = 0;
    for (std::size_t index = 0; index < sectionIndex; ++index)
        bars += plan.sections[index].bars;
    return bars * beatsPerBar;
}
}

TransitionSpec TransitionPlanner::rule(SectionType from, SectionType to) noexcept
{
    for (const auto& candidate : kRules)
        if (matches(candidate, from, to))
            return candidate.spec;
    return kShortFill;
}

TransitionSpec TransitionPlanner::cadence() noexcept
{
    return kCadence;
}

TransitionSpec TransitionPlanner::choose(SectionType from, SectionType to, float intensityJump) noexcept
{
    return upgraded(rule(from, to), intensityJump);
}

TransitionSpec TransitionPlanner::specOf(const SongPlan& plan, std::size_t sectionIndex) noexcept
{
    if (sectionIndex + 1 >= plan.sections.size())
        return cadence();
    const auto& current = plan.sections[sectionIndex];
    const auto& next = plan.sections[sectionIndex + 1];
    return choose(current.type, next.type, next.intensityStart - current.intensityEnd);
}

void TransitionPlanner::assign(std::vector<SongSection>& sections) noexcept
{
    for (std::size_t index = 0; index < sections.size(); ++index)
    {
        auto& current = sections[index];
        if (index + 1 == sections.size())
        {
            current.transitionOut = cadence().kind;
            continue;
        }
        const auto& next = sections[index + 1];
        current.transitionOut = choose(current.type, next.type, next.intensityStart - current.intensityEnd).kind;
    }
}

double TransitionPlanner::spanBeats(const TransitionSpec& spec, double beatsPerBar, int sectionBars) noexcept
{
    const double span = spec.spanBars * beatsPerBar + spec.spanBeats * kBeatLength;
    return std::min(span, sectionBars * beatsPerBar);
}

TransitionWindow TransitionPlanner::windowOf(const SongPlan& plan, std::size_t sectionIndex,
                                             double beatsPerBar) noexcept
{
    if (sectionIndex >= plan.sections.size())
        return {};
    const auto& section = plan.sections[sectionIndex];
    const auto spec = specOf(plan, sectionIndex);
    const double end = sectionStartBeat(plan, sectionIndex + 1, beatsPerBar);
    return {spec.kind, end - spanBeats(spec, beatsPerBar, section.bars), end, spec.silentLastBeat};
}
}
