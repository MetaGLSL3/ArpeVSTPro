#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
#include <vector>

#include "Core/Band/DrumDynamics.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Band/DrumKit.h"
#include "Core/Band/GrooveLibrary2.h"

namespace
{
using arpe::DrumGroove;
using arpe::GrooveBar2;
using arpe::GrooveLibrary2;
using arpe::GrooveTemplate;
using arpe::Meter;
using arpe::MeterKind;
using arpe::SectionType;
namespace GmDrum = arpe::GmDrum;

constexpr int kBarTicks = 192;
constexpr float kFullComplexity = 1.0f;
constexpr std::array<float, 5> kLayers{0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
constexpr std::array<MeterKind, 7> kOtherMeters{MeterKind::TwoFour,    MeterKind::ThreeFour,  MeterKind::FiveFour,
                                                MeterKind::SixEight,   MeterKind::SevenEight, MeterKind::NineEight,
                                                MeterKind::TwelveEight};
constexpr std::array<GrooveTemplate, arpe::kGrooveTemplateCount> kTemplates{
    GrooveTemplate::A,  GrooveTemplate::B,  GrooveTemplate::C,  GrooveTemplate::D,
    GrooveTemplate::V1, GrooveTemplate::V2, GrooveTemplate::V3, GrooveTemplate::V4};
constexpr int kSelectorBars = 1000;

using HitKey = std::tuple<int, int, int>;

std::vector<int> ticksOf(const GrooveBar2& bar, std::uint8_t note, float complexity = kFullComplexity)
{
    std::vector<int> ticks;
    for (const auto& hit : bar)
        if (hit.note == note && hit.threshold <= complexity + 1.0e-4f)
            ticks.push_back(hit.tick);
    std::sort(ticks.begin(), ticks.end());
    return ticks;
}

GrooveBar2 groove(DrumGroove type, GrooveTemplate which, int barInPhrase = 0, MeterKind meter = MeterKind::FourFour)
{
    GrooveBar2 bar;
    GrooveLibrary2::bar(type, Meter{meter}, which, barInPhrase, bar);
    return bar;
}

std::vector<HitKey> signature(const GrooveBar2& bar, float complexity)
{
    GrooveBar2 active;
    GrooveLibrary2::enabled(bar, complexity, active);
    std::vector<HitKey> keys;
    for (const auto& hit : active)
        keys.emplace_back(hit.tick, hit.note, hit.velocity);
    std::sort(keys.begin(), keys.end());
    return keys;
}

bool valid(const GrooveBar2& bar, float complexity)
{
    GrooveBar2 active;
    GrooveLibrary2::enabled(bar, complexity, active);
    arpe::KitBar kit;
    GrooveLibrary2::toKit(active, kit);
    arpe::DrumKit::assignLimbs(kit);
    return arpe::DrumKit::validate(kit);
}

struct SectionRun
{
    SectionType type;
    int bars;
};

std::vector<SectionRun> songShape(int stretch)
{
    return {{SectionType::Intro, 4 + stretch},     {SectionType::Verse, 8 + stretch},
            {SectionType::PreChorus, 4 + stretch}, {SectionType::Chorus, 8 + stretch},
            {SectionType::Verse, 6 + stretch},     {SectionType::Chorus, 8},
            {SectionType::Bridge, 8 + stretch},    {SectionType::Solo, 8},
            {SectionType::Breakdown, 4 + stretch}, {SectionType::Chorus, 8 + stretch},
            {SectionType::Outro, 4 + stretch}};
}
}

TEST_CASE("the exact fixtures of the groove library are reproduced hit by hit", "[band][groove]")
{
    using namespace GmDrum;
    const auto pop = groove(DrumGroove::Pop, GrooveTemplate::A);
    CHECK(ticksOf(pop, kKick) == std::vector<int>{0, 72, 96});
    CHECK(ticksOf(pop, kSnare) == std::vector<int>{48, 144});
    CHECK(ticksOf(pop, kClosedHat) == std::vector<int>{0, 24, 48, 72, 96, 120, 144, 168});
    for (const auto& hit : pop)
        if (hit.note == kClosedHat)
            CHECK(hit.velocity == (hit.tick % 48 == 0 ? 78 : 64));

    const auto popLift = groove(DrumGroove::Pop, GrooveTemplate::B);
    CHECK(ticksOf(popLift, kRide) == std::vector<int>{0, 48, 96, 144});
    CHECK(ticksOf(popLift, kClosedHat) == std::vector<int>{24, 72, 120, 168});
    CHECK(ticksOf(popLift, kOpenHat) == std::vector<int>{168});
    CHECK(ticksOf(popLift, kOpenHat, 0.5f).empty());
    GrooveBar2 liftedNow;
    GrooveLibrary2::enabled(popLift, 0.75f, liftedNow);
    CHECK(ticksOf(liftedNow, kOpenHat) == std::vector<int>{168});
    CHECK(ticksOf(liftedNow, kClosedHat) == std::vector<int>{24, 72, 120});

    const auto rock = groove(DrumGroove::Rock, GrooveTemplate::A);
    CHECK(ticksOf(rock, kKick) == std::vector<int>{0, 96, 120});
    CHECK(ticksOf(rock, kSnare) == std::vector<int>{48, 144});
    CHECK(ticksOf(rock, kClosedHat) == std::vector<int>{0, 24, 48, 72, 96, 120, 144, 168});

    const auto funk = groove(DrumGroove::Funk, GrooveTemplate::A);
    CHECK(ticksOf(funk, kKick) == std::vector<int>{0, 60, 108});
    CHECK(ticksOf(funk, kSnare, 0.0f) == std::vector<int>{48, 144});
    CHECK(ticksOf(funk, kSnare, 0.5f) == std::vector<int>{36, 48, 60, 132, 144, 156});
    CHECK(ticksOf(funk, kClosedHat).size() == 16);
    for (const auto& hit : funk)
    {
        if (hit.note == kSnare && hit.velocity == 30)
            CHECK(hit.threshold == 0.5f);
        if (hit.note == kClosedHat)
            CHECK((hit.tick % 12) == 0);
    }

    const auto swing = groove(DrumGroove::Swing, GrooveTemplate::A);
    CHECK(ticksOf(swing, kRide) == std::vector<int>{0, 48, 80, 96, 144, 176});
    CHECK(ticksOf(swing, kPedalHat) == std::vector<int>{48, 144});
    CHECK(ticksOf(swing, kKick) == std::vector<int>{0, 48, 96, 144});
    for (const auto& hit : swing)
        if (hit.note == kKick)
        {
            CHECK(hit.velocity == 30);
            CHECK(hit.threshold == 0.6f);
        }

    const auto bossa = groove(DrumGroove::Bossa, GrooveTemplate::A);
    CHECK(ticksOf(bossa, kSideStick) == std::vector<int>{0, 72, 120, 168});
    CHECK(ticksOf(bossa, kKick) == std::vector<int>{0, 72, 96, 168});
    CHECK(ticksOf(bossa, kClosedHat) == std::vector<int>{0, 24, 48, 72, 96, 120, 144, 168});
    CHECK(ticksOf(groove(DrumGroove::Bossa, GrooveTemplate::A, 1), kSideStick) != ticksOf(bossa, kSideStick));

    const auto half = groove(DrumGroove::HalfTime, GrooveTemplate::A);
    CHECK(ticksOf(half, kKick) == std::vector<int>{0});
    CHECK(ticksOf(half, kSnare) == std::vector<int>{96});
    CHECK(ticksOf(half, kClosedHat) == std::vector<int>{0, 24, 48, 72, 96, 120, 144, 168});
}

TEST_CASE("a crash opens the first bar of a section in the lifted pop groove", "[band][groove]")
{
    arpe::DrumSettings settings;
    settings.groove = DrumGroove::Pop;
    settings.complexity = 1.0f;
    arpe::BarContext context;
    context.active = true;
    context.sectionType = SectionType::Chorus;
    context.sectionIndex = 2;
    context.barInSection = 0;
    context.barsInSection = 8;
    context.intensityStart = 0.85f;
    context.intensityEnd = 0.85f;
    arpe::KitBar kit;
    arpe::DrumEngine::planKit(settings, context, {}, 8, kit);
    bool crash = false;
    bool ride = false;
    for (const auto& hit : kit)
    {
        crash = crash || (hit.note == GmDrum::kCrash && hit.tick == 0);
        ride = ride || hit.note == GmDrum::kRide;
    }
    CHECK(crash);
    CHECK(ride);
}

TEST_CASE("every groove has eight templates in 4/4 and two in the other meters, all valid", "[band][groove]")
{
    for (int index = 0; index < arpe::kDrumGrooveCount; ++index)
    {
        const auto type = static_cast<DrumGroove>(index);
        for (const auto which : kTemplates)
        {
            const auto bar = groove(type, which);
            INFO("groove " << index << " template " << static_cast<int>(which));
            CHECK(bar.size() > 0);
            for (const float complexity : kLayers)
                CHECK(valid(bar, complexity));
        }
        for (const auto meter : kOtherMeters)
            for (const auto which : {GrooveTemplate::A, GrooveTemplate::B})
            {
                const auto bar = groove(type, which, 0, meter);
                INFO("groove " << index << " meter " << static_cast<int>(meter));
                CHECK(bar.size() > 0);
                for (const auto& hit : bar)
                    CHECK(hit.tick < arpe::GrooveLibrary2::ticksPerBar(Meter{meter}));
                for (const float complexity : kLayers)
                    CHECK(valid(bar, complexity));
            }
    }
}

TEST_CASE("the templates of a groove differ from its main pattern", "[band][groove]")
{
    for (int index = 0; index < arpe::kDrumGrooveCount; ++index)
    {
        const auto type = static_cast<DrumGroove>(index);
        const auto main = signature(groove(type, GrooveTemplate::A), 0.5f);
        for (const auto which : kTemplates)
        {
            if (which == GrooveTemplate::A)
                continue;
            INFO("groove " << index << " template " << static_cast<int>(which));
            CHECK(signature(groove(type, which), 0.5f) != main);
        }
    }
}

TEST_CASE("follow style resolves to the groove of the song style", "[band][groove]")
{
    using S = arpe::ImprovStyle;
    const std::map<S, DrumGroove> expected{{S::Pop, DrumGroove::Pop},
                                           {S::Rock, DrumGroove::Rock},
                                           {S::Funk, DrumGroove::Funk},
                                           {S::Latin, DrumGroove::Samba},
                                           {S::Blues, DrumGroove::Shuffle},
                                           {S::Bebop, DrumGroove::Swing},
                                           {S::Ballad, DrumGroove::Ballad},
                                           {S::Modal, DrumGroove::HalfTime},
                                           {S::Ambient, DrumGroove::AmbientPulse},
                                           {S::Classical, DrumGroove::Ballad},
                                           {S::Cinematic, DrumGroove::HalfTime},
                                           {S::LoFi, DrumGroove::LoFi}};
    CHECK(expected.size() == static_cast<std::size_t>(arpe::kImprovStyleCount));
    for (const auto& [style, groove] : expected)
        CHECK(GrooveLibrary2::resolve(DrumGroove::FollowStyle, style) == groove);
    CHECK(GrooveLibrary2::resolve(DrumGroove::Funk, S::Pop) == DrumGroove::Funk);
}

TEST_CASE("each complexity layer only adds hits", "[band][groove]")
{
    for (int index = 0; index < arpe::kDrumGrooveCount; ++index)
        for (const auto which : kTemplates)
        {
            const auto bar = groove(static_cast<DrumGroove>(index), which);
            std::size_t previous = 0;
            std::set<HitKey> earlier;
            for (const float complexity : kLayers)
            {
                std::set<HitKey> layer;
                for (const auto& hit : bar)
                    if (hit.threshold <= complexity + 1.0e-4f)
                        layer.emplace(hit.tick, hit.note, hit.velocity);
                CHECK(layer.size() >= previous);
                CHECK(std::includes(layer.begin(), layer.end(), earlier.begin(), earlier.end()));
                previous = layer.size();
                earlier = layer;
            }
        }
    CHECK(signature(groove(DrumGroove::Funk, GrooveTemplate::A), 0.0f) !=
          signature(groove(DrumGroove::Funk, GrooveTemplate::A), 1.0f));
}

TEST_CASE("the selector never repeats an identical bar twice in a row at complexity 0.5", "[band][groove]")
{
    constexpr float kComplexity = 0.5f;
    for (int index = 0; index < arpe::kDrumGrooveCount; ++index)
        for (const int stretch : {0, 1, 3})
        {
            const auto type = static_cast<DrumGroove>(index);
            std::vector<HitKey> previous;
            std::int64_t bar = 0;
            while (bar < kSelectorBars)
                for (const auto& run : songShape(stretch))
                    for (int inSection = 0; inSection < run.bars && bar < kSelectorBars; ++inSection, ++bar)
                    {
                        const arpe::SelectionRequest request{run.type,    inSection, run.bars,     bar,
                                                             kComplexity, 0.5f,      99u + stretch};
                        const auto selection = GrooveLibrary2::select(request);
                        GrooveBar2 selected;
                        GrooveLibrary2::selected(type, Meter{}, selection, static_cast<int>(bar % 2), selected);
                        const auto keys = signature(selected, kComplexity);
                        INFO("groove " << index << " bar " << bar << " section " << static_cast<int>(run.type));
                        CHECK(keys != previous);
                        previous = keys;
                    }
        }
}

TEST_CASE("the selector follows the phrase, the section base and repeats exactly", "[band][groove]")
{
    using arpe::GrooveSelection;
    arpe::SelectionRequest request{SectionType::Verse, 0, 8, 0, 0.1f, 0.0f, 5};
    CHECK(GrooveLibrary2::select(request) == GrooveSelection{GrooveTemplate::A, 0});
    request.bar = 1;
    request.barInSection = 1;
    CHECK(GrooveLibrary2::select(request) == GrooveSelection{GrooveTemplate::A, 0});
    request.complexity = 0.5f;
    CHECK(GrooveLibrary2::select(request).variation > 0);
    request.bar = 2;
    CHECK(GrooveLibrary2::select(request) == GrooveSelection{GrooveTemplate::A, 0});
    request.bar = 3;
    const auto fourth = GrooveLibrary2::select(request);
    CHECK((fourth.base == GrooveTemplate::D || fourth.variation == 4));

    for (const auto section : {SectionType::Intro, SectionType::Bridge, SectionType::Breakdown})
    {
        request.section = section;
        request.bar = 0;
        request.barInSection = 0;
        CHECK(GrooveLibrary2::select(request).base == GrooveTemplate::C);
    }
    request.section = SectionType::Chorus;
    CHECK(GrooveLibrary2::select(request).base == GrooveTemplate::B);
    request.section = SectionType::PreChorus;
    request.barsInSection = 8;
    request.barInSection = 5;
    CHECK(GrooveLibrary2::select(request).base == GrooveTemplate::A);
    request.barInSection = 6;
    CHECK(GrooveLibrary2::select(request).base == GrooveTemplate::D);
    request.barInSection = 7;
    CHECK(GrooveLibrary2::select(request) == GrooveSelection{GrooveTemplate::D, 0});

    request.section = SectionType::Verse;
    request.bar = 1;
    request.barInSection = 1;
    request.barsInSection = 8;
    request.complexity = 0.5f;
    for (int repeat = 0; repeat < 3; ++repeat)
        CHECK(GrooveLibrary2::select(request) == GrooveLibrary2::select(request));
    std::set<int> variations;
    for (std::uint64_t seed = 0; seed < 64; ++seed)
    {
        request.seed = seed;
        variations.insert(GrooveLibrary2::select(request).variation);
    }
    CHECK(variations.size() == 4);
}

TEST_CASE("the pre-fill template flams its last snare when the engine plans it", "[band][groove]")
{
    const auto fill = groove(DrumGroove::Rock, GrooveTemplate::D);
    int flagged = 0;
    for (const auto& hit : fill)
        flagged += (hit.flags & arpe::GrooveFlag::kFlam) != 0 ? 1 : 0;
    CHECK(flagged == 1);

    arpe::KitBar kit;
    arpe::GrooveBar2 active;
    GrooveLibrary2::enabled(fill, 1.0f, active);
    GrooveLibrary2::toKit(active, kit);
    arpe::DrumKit::assignLimbs(kit);
    const std::size_t count = kit.size();
    for (std::size_t index = 0; index < count; ++index)
        if (kit[index].flam)
            CHECK(arpe::DrumDynamics::addFlam(kit, index, 120.0));
    arpe::DrumKit::sortByTick(kit);
    CHECK(kit.size() == count + 1);
    CHECK(arpe::DrumKit::validate(kit));
}
