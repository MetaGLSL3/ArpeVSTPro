#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "Core/Band/DrumEngine.h"
#include "Core/Band/FillPlanner.h"
#include "Core/Band/GrooveLibrary2.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/TransitionPlanner.h"

namespace
{
using arpe::BarContext;
using arpe::DrumTransition;
using arpe::FillKind;
using arpe::ImprovStyle;
using arpe::SectionType;
using arpe::SongConductor;
using arpe::SongPlan;
using arpe::TransitionPlanner;
namespace GmDrum = arpe::GmDrum;

constexpr int kBarTicks = 192;
constexpr int kBeatTicks = 48;
constexpr int kLastSixteenth = kBarTicks - 12;
constexpr int kGridTicks = 24;
constexpr int kSongBars = 96;
constexpr int kBuildFirstVelocity = 60;
constexpr int kBuildLastVelocity = 118;
constexpr double kSoloRatio = 0.85;
constexpr double kLockedShare = 0.9;
constexpr std::array<std::uint32_t, 8> kSeeds{1, 7, 42, 99, 1234, 4321, 99991, 31337};
constexpr std::array<ImprovStyle, 3> kStyles{ImprovStyle::Pop, ImprovStyle::Rock, ImprovStyle::Funk};

std::unique_ptr<SongPlan> planOf(ImprovStyle style, std::uint32_t seed)
{
    auto plan = std::make_unique<SongPlan>();
    arpe::SongInputs inputs;
    inputs.bpm = 120.0;
    inputs.settings.style = style;
    inputs.settings.seed = seed;
    inputs.settings.lengthUnit = arpe::SongLengthUnit::Bars;
    inputs.settings.barsTarget = kSongBars;
    inputs.settings.preChorus = true;
    inputs.settings.breakdown = true;
    arpe::SongBuilder::build(inputs, *plan);
    return plan;
}

arpe::DrumSettings settingsOf(ImprovStyle style, std::uint32_t seed)
{
    arpe::DrumSettings settings;
    settings.followed = style;
    settings.seed = seed;
    settings.complexity = 0.8f;
    return settings;
}

struct Planned
{
    BarContext context;
    arpe::KitBar kit;
    arpe::DrumBar notes;
    bool fill = false;
};

Planned plannedBar(const SongPlan& plan, const arpe::DrumSettings& settings, int bar,
                   const arpe::DrumAttackMaps& maps = {})
{
    Planned planned;
    planned.context = SongConductor::contextFor(plan, bar);
    planned.fill = arpe::DrumEngine::planKit(settings, planned.context, maps, bar, planned.kit);
    arpe::DrumEngine::toNotes(settings, planned.context, bar, planned.kit, planned.notes);
    return planned;
}

template <typename Visit> void forEachSong(Visit&& visit)
{
    for (const auto style : kStyles)
        for (const auto seed : kSeeds)
        {
            const auto plan = planOf(style, seed);
            visit(*plan, settingsOf(style, seed));
        }
}

bool isFillSpec(DrumTransition kind)
{
    return kind != DrumTransition::None && kind != DrumTransition::StopTime && kind != DrumTransition::KickCrash;
}

int lastBarOf(const SongPlan& plan, std::size_t section)
{
    return plan.sectionStarts[section] + plan.sections[section].bars - 1;
}

bool isKick(std::uint8_t note)
{
    return note == GmDrum::kKick || note == GmDrum::kAcousticKick;
}

bool hasHit(const arpe::KitBar& kit, int tick, bool kick)
{
    return std::any_of(kit.begin(), kit.end(), [&](const arpe::KitHit& hit) {
        return hit.tick == tick && (kick ? isKick(hit.note) : hit.note == GmDrum::kCrash);
    });
}

std::vector<std::uint8_t> snareVelocities(const Planned& first, const Planned& second)
{
    std::vector<std::uint8_t> velocities;
    for (const auto* planned : {&first, &second})
        for (const auto& note : planned->notes)
            if (note.pitch == GmDrum::kSnare)
                velocities.push_back(note.velocity);
    return velocities;
}
}

TEST_CASE("every fill ends on the last sixteenth and nothing sounds after it", "[band][fill]")
{
    int fills = 0;
    forEachSong([&](const SongPlan& plan, const arpe::DrumSettings& settings) {
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            const auto planned = plannedBar(plan, settings, bar);
            if (!planned.fill || planned.context.transitionBarsLeft > 1)
                continue;
            ++fills;
            int last = 0;
            for (const auto& hit : planned.kit)
                last = std::max(last, hit.tick);
            CHECK(last == kLastSixteenth);
        }
    });
    CHECK(fills > 0);
}

TEST_CASE("fill lengths are multiples of a sixteenth", "[band][fill]")
{
    const std::array<FillKind, 9> kinds{FillKind::None,       FillKind::ShortSnare, FillKind::QuarterFill,
                                        FillKind::HalfBar,    FillKind::FullBar,    FillKind::SnareBuild,
                                        FillKind::TomCascade, FillKind::StopTime,   FillKind::FlamBreak};
    for (const auto kind : kinds)
        for (const int barTicks : {96, 144, 168, 192, 216, 240, 288})
        {
            const int length = arpe::FillPlanner::lengthTicks(kind, barTicks);
            CHECK(length % arpe::FillPlanner::kSixteenthTicks == 0);
            CHECK(arpe::FillPlanner::startTick(kind, barTicks) + length == barTicks);
        }
}

TEST_CASE("section transitions produce the planned drum figures", "[band][fill]")
{
    int shortFills = 0;
    int pre = 0;
    int stops = 0;
    forEachSong([&](const SongPlan& plan, const arpe::DrumSettings& settings) {
        for (std::size_t index = 0; index + 1 < plan.sections.size(); ++index)
        {
            const auto from = plan.sections[index].type;
            const auto to = plan.sections[index + 1].type;
            const auto spec = TransitionPlanner::specOf(plan, index);
            const int last = lastBarOf(plan, index);
            const auto planned = plannedBar(plan, settings, last);
            if (from == SectionType::Chorus && to == SectionType::Verse)
            {
                CHECK(planned.fill);
                CHECK((spec.drums == DrumTransition::ShortFill || spec.drums == DrumTransition::HalfBarFill));
                ++shortFills;
            }
            if (spec.drums == DrumTransition::SnareBuild && plan.sections[index].bars >= 2)
            {
                const auto previous = plannedBar(plan, settings, last - 1);
                const auto velocities = snareVelocities(previous, planned);
                REQUIRE_FALSE(velocities.empty());
                CHECK(std::is_sorted(velocities.begin(), velocities.end()));
                CHECK(velocities.front() == kBuildFirstVelocity);
                CHECK(velocities.back() == kBuildLastVelocity);
                ++pre;
            }
            if (spec.drums == DrumTransition::StopTime)
            {
                for (const auto& hit : planned.kit)
                    CHECK(hit.tick < kBarTicks - kBeatTicks);
                ++stops;
            }
        }
    });
    CHECK(shortFills > 0);
    CHECK(pre > 0);
    CHECK(stops > 0);
}

TEST_CASE("the number of fills equals the number of fill transitions", "[band][fill]")
{
    forEachSong([&](const SongPlan& plan, const arpe::DrumSettings& settings) {
        int expected = 0;
        for (std::size_t index = 0; index + 1 < plan.sections.size(); ++index)
            if (isFillSpec(TransitionPlanner::specOf(plan, index).drums))
                ++expected;
        int fills = 0;
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            const auto context = SongConductor::contextFor(plan, bar);
            if (context.transitionBarsLeft != 1)
                continue;
            if (plannedBar(plan, settings, bar).fill)
                ++fills;
        }
        CHECK(fills == expected);
    });
}

TEST_CASE("the first bar after a fill holds a crash and a kick at tick 0", "[band][fill]")
{
    int checked = 0;
    forEachSong([&](const SongPlan& plan, const arpe::DrumSettings& settings) {
        for (int bar = 0; bar + 1 < plan.totalBars; ++bar)
        {
            if (!plannedBar(plan, settings, bar).fill)
                continue;
            const auto next = plannedBar(plan, settings, bar + 1);
            if (next.context.barInSection != 0)
                continue;
            CHECK(hasHit(next.kit, 0, true));
            CHECK(hasHit(next.kit, 0, false));
            ++checked;
        }
    });
    CHECK(checked > 0);
}

TEST_CASE("lock to bass aligns kicks with bass attacks", "[band][fill][bass]")
{
    arpe::AttackMap bass;
    bass.reset(arpe::Meter{});
    for (int tick = 0; tick < kBarTicks; tick += kGridTicks)
        bass.markTick(tick);
    int attacks = 0;
    int matched = 0;
    forEachSong([&](const SongPlan& plan, arpe::DrumSettings settings) {
        settings.lockBass = 1.0f;
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            auto context = SongConductor::contextFor(plan, bar);
            if (context.sectionType != SectionType::Chorus || context.transitionBarsLeft != 0)
                continue;
            arpe::KitBar kit;
            arpe::DrumEngine::planKit(settings, context, {&bass, nullptr}, bar, kit);
            for (int tick = 0; tick < kBarTicks; tick += kGridTicks)
            {
                ++attacks;
                matched += hasHit(kit, tick, true) ? 1 : 0;
            }
        }
    });
    REQUIRE(attacks > 0);
    CHECK(static_cast<double>(matched) / attacks >= kLockedShare);
}

TEST_CASE("without lock the kick pattern equals the groove", "[band][fill][bass]")
{
    arpe::AttackMap bass;
    bass.reset(arpe::Meter{});
    for (int tick = 0; tick < kBarTicks; tick += kGridTicks)
        bass.markTick(tick);
    forEachSong([&](const SongPlan& plan, arpe::DrumSettings settings) {
        settings.lockBass = 0.0f;
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            auto context = SongConductor::contextFor(plan, bar);
            context.chordChanges.clear();
            context.nextChord = context.chord;
            arpe::KitBar locked;
            arpe::KitBar free;
            arpe::DrumEngine::planKit(settings, context, {&bass, nullptr}, bar, locked);
            arpe::DrumEngine::planKit(settings, context, {}, bar, free);
            std::vector<int> lockedKicks;
            std::vector<int> freeKicks;
            for (const auto& hit : locked)
                if (isKick(hit.note))
                    lockedKicks.push_back(hit.tick);
            for (const auto& hit : free)
                if (isKick(hit.note))
                    freeKicks.push_back(hit.tick);
            CHECK(lockedKicks == freeKicks);
        }
    });
}

TEST_CASE("solo velocities stay below the neighbouring chorus", "[band][fill]")
{
    double soloSum = 0.0;
    double chorusSum = 0.0;
    int soloCount = 0;
    int chorusCount = 0;
    forEachSong([&](const SongPlan& plan, const arpe::DrumSettings& settings) {
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            const auto planned = plannedBar(plan, settings, bar);
            const bool solo = planned.context.sectionType == SectionType::Solo;
            const bool chorus = planned.context.sectionType == SectionType::Chorus;
            for (const auto& note : planned.notes)
            {
                (solo ? soloSum : chorusSum) += (solo || chorus) ? note.velocity : 0;
                (solo ? soloCount : chorusCount) += (solo || chorus) ? 1 : 0;
            }
        }
    });
    if (soloCount == 0)
        SUCCEED("no solo in the corpus");
    else
        CHECK(soloSum / soloCount <= kSoloRatio * chorusSum / chorusCount);
}

TEST_CASE("fill style limits and upgrades the fills", "[band][fill]")
{
    BarContext context;
    context.drumTransition = DrumTransition::HalfBarFill;
    context.transitionBarsLeft = 1;
    context.transitionBars = 1;
    CHECK(arpe::FillPlanner::kindOf(context, arpe::FillStyle::Auto, 1, 3) == FillKind::HalfBar);
    CHECK(arpe::FillPlanner::kindOf(context, arpe::FillStyle::Minimal, 1, 3) == FillKind::ShortSnare);
    CHECK(arpe::FillPlanner::kindOf(context, arpe::FillStyle::Busy, 1, 3) == FillKind::TomCascade);
    context.drumTransition = DrumTransition::ShortFill;
    CHECK(arpe::FillPlanner::kindOf(context, arpe::FillStyle::Busy, 1, 3) == FillKind::QuarterFill);
}

TEST_CASE("drum planning with fills is deterministic", "[band][fill]")
{
    forEachSong([&](const SongPlan& plan, const arpe::DrumSettings& settings) {
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            const auto first = plannedBar(plan, settings, bar);
            const auto second = plannedBar(plan, settings, bar);
            REQUIRE(first.notes.size() == second.notes.size());
            for (std::size_t index = 0; index < first.notes.size(); ++index)
            {
                CHECK(first.notes[index].ppq == second.notes[index].ppq);
                CHECK(first.notes[index].pitch == second.notes[index].pitch);
                CHECK(first.notes[index].velocity == second.notes[index].velocity);
            }
        }
    });
}

TEST_CASE("a bridge into a chorus plays a two bar snare build", "[band][fill]")
{
    constexpr std::uint32_t kSeedSearch = 400;
    int found = 0;
    for (std::uint32_t seed = 1; seed <= kSeedSearch && found < 3; ++seed)
    {
        const auto plan = planOf(ImprovStyle::Rock, seed);
        const auto settings = settingsOf(ImprovStyle::Rock, seed);
        for (std::size_t index = 0; index + 1 < plan->sections.size(); ++index)
        {
            if (plan->sections[index].type != SectionType::Bridge || plan->sections[index].bars < 2)
                continue;
            plan->sections[index + 1].type = SectionType::Chorus;
            const int last = lastBarOf(*plan, index);
            const auto velocities =
                snareVelocities(plannedBar(*plan, settings, last - 1), plannedBar(*plan, settings, last));
            REQUIRE_FALSE(velocities.empty());
            CHECK(std::is_sorted(velocities.begin(), velocities.end()));
            CHECK(velocities.front() == kBuildFirstVelocity);
            CHECK(velocities.back() == kBuildLastVelocity);
            ++found;
        }
    }
    CHECK(found > 0);
}
