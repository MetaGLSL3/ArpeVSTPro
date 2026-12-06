#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Core/Band/DrumDynamics.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Band/DrumKit.h"
#include "Core/Band/GrooveLibrary2.h"

namespace
{
using arpe::BarContext;
using arpe::DrumKit;
using arpe::DrumLimb;
using arpe::KitBar;
using arpe::KitHit;
using arpe::SectionType;
using arpe::VelocityClass;
namespace GmDrum = arpe::GmDrum;

constexpr std::array<arpe::MeterKind, arpe::kMeterCount> kMeters{
    arpe::MeterKind::TwoFour,  arpe::MeterKind::ThreeFour,  arpe::MeterKind::FourFour,  arpe::MeterKind::FiveFour,
    arpe::MeterKind::SixEight, arpe::MeterKind::SevenEight, arpe::MeterKind::NineEight, arpe::MeterKind::TwelveEight};
constexpr std::array<SectionType, arpe::kSectionTypeCount> kSections{
    SectionType::Intro,  SectionType::Verse, SectionType::PreChorus, SectionType::Chorus,
    SectionType::Bridge, SectionType::Solo,  SectionType::Breakdown, SectionType::Outro};
constexpr int kSectionBars = 8;
constexpr std::int64_t kBar = 5;

struct Variation
{
    float complexity;
    float intensity;
    bool fill;
    bool chordChange;
};

std::vector<Variation> variations()
{
    std::vector<Variation> all;
    for (const float complexity : {0.0f, 0.5f, 1.0f})
        for (const float intensity : {0.2f, 0.95f})
            for (const bool fill : {false, true})
                all.push_back({complexity, intensity, fill, fill == (complexity > 0.25f)});
    return all;
}

BarContext contextOf(SectionType section, const Variation& variation, int barInSection = 3)
{
    BarContext context;
    context.active = true;
    context.bar = static_cast<int>(kBar);
    context.sectionType = section;
    context.sectionIndex = 1;
    context.barInSection = static_cast<std::uint16_t>(barInSection);
    context.barsInSection = kSectionBars;
    context.intensityStart = variation.intensity;
    context.intensityEnd = variation.intensity;
    context.transitionOut = variation.fill ? arpe::TransitionKind::DrumFill : arpe::TransitionKind::None;
    if (variation.chordChange)
        context.chordChanges.push_back({1.0, arpe::Chord{}, 1});
    return context;
}

arpe::DrumSettings settingsOf(arpe::DrumGroove groove, arpe::MeterKind meter, float complexity)
{
    arpe::DrumSettings settings;
    settings.groove = groove;
    settings.meter = arpe::Meter{meter};
    settings.complexity = complexity;
    settings.seed = 31;
    return settings;
}

KitHit hit(int tick, std::uint8_t note, std::uint8_t velocity, bool anchor = false)
{
    KitHit result;
    result.tick = tick;
    result.note = note;
    result.velocity = velocity;
    result.anchor = anchor;
    result.lengthTicks = DrumKit::kDefaultLengthTicks;
    return result;
}

int countOf(const KitBar& bar, std::uint8_t note)
{
    int total = 0;
    for (const auto& entry : bar)
        total += entry.note == note ? 1 : 0;
    return total;
}

template <typename Visit>
void forEachCorpusBar(Visit&& visit)
{
    arpe::AttackMap bass;
    arpe::AttackMap comp;
    for (int groove = 0; groove < arpe::kDrumGrooveCount; ++groove)
        for (const auto meter : kMeters)
        {
            bass.reset(arpe::Meter{meter});
            comp.reset(arpe::Meter{meter});
            for (int tick = 0; tick < bass.size(); tick += arpe::GrooveLibrary2::kTicksPerEighth)
            {
                bass.markTick(tick);
                comp.markTick(tick + arpe::GrooveLibrary2::kTicksPerSixteenth);
            }
            for (const auto section : kSections)
                for (const auto& variation : variations())
                {
                    const auto settings =
                        settingsOf(static_cast<arpe::DrumGroove>(groove), meter, variation.complexity);
                    const auto context = contextOf(section, variation);
                    KitBar kit;
                    const bool fill = arpe::DrumEngine::planKit(settings, context, {&bass, &comp}, kBar, kit);
                    arpe::DrumBar notes;
                    arpe::DrumEngine::toNotes(settings, context, kBar, kit, notes);
                    visit(settings, context, kit, notes, fill);
                }
        }
}
}

TEST_CASE("the 48-tick grid gives the expected bar lengths", "[band][drumkit]")
{
    CHECK(arpe::GrooveLibrary2::kTicksPerSixteenth == 12);
    CHECK(arpe::GrooveLibrary2::kTicksPerEighth == 24);
    CHECK(arpe::GrooveLibrary2::kTicksPerTripletEighth == 16);
    CHECK(arpe::GrooveLibrary2::kTicksPerThirtySecond == 6);
    const std::array<int, arpe::kMeterCount> expected{96, 144, 192, 240, 144, 168, 216, 288};
    for (std::size_t index = 0; index < kMeters.size(); ++index)
        CHECK(arpe::GrooveLibrary2::ticksPerBar(arpe::Meter{kMeters[index]}) == expected[index]);

    arpe::GrooveBar legacy;
    arpe::GrooveLibrary::bar(arpe::DrumGroove::Rock, arpe::Meter{}, legacy);
    KitBar converted;
    arpe::GrooveLibrary2::convert(legacy, 1.0f, converted);
    REQUIRE(converted.size() == legacy.size());
    for (std::size_t index = 0; index < legacy.size(); ++index)
        CHECK(converted[index].tick == legacy[index].tick * 4);
}

TEST_CASE("each drum note maps to its limb", "[band][drumkit]")
{
    for (const auto note : {GmDrum::kKick, GmDrum::kAcousticKick})
        CHECK(DrumKit::limbOf(note) == DrumLimb::RightFoot);
    CHECK(DrumKit::limbOf(GmDrum::kPedalHat) == DrumLimb::LeftFoot);
    for (const auto note :
         {GmDrum::kClosedHat, GmDrum::kOpenHat, GmDrum::kRide, GmDrum::kSecondRide, GmDrum::kRideBell, GmDrum::kCrash,
          GmDrum::kSecondCrash, GmDrum::kChinese, GmDrum::kSplash, GmDrum::kShaker, GmDrum::kCabasa})
        CHECK(DrumKit::limbOf(note) == DrumLimb::RightHand);
    for (const auto note : {GmDrum::kSideStick, GmDrum::kSnare, GmDrum::kElectricSnare, GmDrum::kClap})
        CHECK(DrumKit::limbOf(note) == DrumLimb::LeftHand);

    KitBar toms;
    toms.push_back(hit(0, GmDrum::kHighTom, 90));
    toms.push_back(hit(24, GmDrum::kSnare, 90));
    toms.push_back(hit(24, GmDrum::kLowTom, 90));
    DrumKit::assignLimbs(toms);
    CHECK(toms[0].limb == DrumLimb::LeftHand);
    CHECK(toms[2].limb == DrumLimb::RightHand);
}

TEST_CASE("repair fixes injected violations and keeps anchors", "[band][drumkit]")
{
    KitBar doubled;
    doubled.push_back(hit(0, GmDrum::kKick, 100, true));
    doubled.push_back(hit(6, GmDrum::kKick, 70));
    doubled.push_back(hit(12, GmDrum::kKick, 70));
    DrumKit::assignLimbs(doubled);
    CHECK_FALSE(DrumKit::validate(doubled));
    DrumKit::repair(doubled);
    CHECK(DrumKit::validate(doubled));
    REQUIRE(doubled.size() == 2);
    CHECK(doubled[0].tick == 0);
    CHECK(doubled[1].tick == 12);

    KitBar cymbals;
    cymbals.push_back(hit(48, GmDrum::kClosedHat, 120));
    cymbals.push_back(hit(48, GmDrum::kCrash, 90));
    DrumKit::assignLimbs(cymbals);
    CHECK_FALSE(DrumKit::validate(cymbals));
    DrumKit::repair(cymbals);
    REQUIRE(cymbals.size() == 1);
    CHECK(cymbals[0].note == GmDrum::kCrash);

    KitBar crowded;
    crowded.push_back(hit(96, GmDrum::kClosedHat, 80));
    crowded.push_back(hit(96, GmDrum::kSnare, 90));
    crowded.push_back(hit(96, GmDrum::kHighTom, 90));
    DrumKit::assignLimbs(crowded);
    CHECK_FALSE(DrumKit::validate(crowded));
    DrumKit::repair(crowded);
    CHECK(DrumKit::validate(crowded));
    CHECK(countOf(crowded, GmDrum::kClosedHat) == 0);
    CHECK(crowded.size() == 2);

    KitBar anchors;
    anchors.push_back(hit(0, GmDrum::kKick, 100, true));
    anchors.push_back(hit(0, GmDrum::kCrash, 110, true));
    anchors.push_back(hit(0, GmDrum::kClosedHat, 70));
    DrumKit::assignLimbs(anchors);
    DrumKit::repair(anchors);
    CHECK(countOf(anchors, GmDrum::kKick) == 1);
    CHECK(countOf(anchors, GmDrum::kCrash) == 1);
}

TEST_CASE("open hats are closed by the hat state machine", "[band][drumkit]")
{
    constexpr int kBarTicks = 192;
    KitBar bar;
    bar.push_back(hit(120, GmDrum::kOpenHat, 80));
    bar.push_back(hit(168, GmDrum::kOpenHat, 80));
    DrumKit::assignLimbs(bar);
    DrumKit::closeHats(bar, kBarTicks, false);
    CHECK(DrumKit::openHatsClosed(bar, kBarTicks, false));
    CHECK(countOf(bar, GmDrum::kPedalHat) == 1);
    CHECK(countOf(bar, GmDrum::kOpenHat) == 2);
    CHECK(DrumKit::hatStateAt(bar, 130) == arpe::HatState::Open);
    CHECK(DrumKit::hatStateAt(bar, 150) == arpe::HatState::Closed);
    for (const auto& entry : bar)
        if (entry.note == GmDrum::kOpenHat)
            CHECK(entry.lengthTicks == 24);

    KitBar fill;
    fill.push_back(hit(96, GmDrum::kOpenHat, 80));
    fill.push_back(hit(108, GmDrum::kClosedHat, 70));
    fill.push_back(hit(184, GmDrum::kOpenHat, 80));
    DrumKit::closeHats(fill, kBarTicks, true);
    CHECK(countOf(fill, GmDrum::kOpenHat) == 1);
    CHECK(DrumKit::hatStateAt(fill, 100) == arpe::HatState::HalfOpen);
    CHECK(DrumKit::openHatsClosed(fill, kBarTicks, true));
}

TEST_CASE("every generated bar of the corpus is valid and closes its open hats", "[band][drumkit]")
{
    int bars = 0;
    int openHats = 0;
    forEachCorpusBar([&](const arpe::DrumSettings& settings, const BarContext&, const KitBar& kit, const arpe::DrumBar&,
                         bool fill) {
        ++bars;
        openHats += countOf(kit, GmDrum::kOpenHat);
        INFO("groove " << static_cast<int>(settings.groove) << " meter " << static_cast<int>(settings.meter.kind()));
        CHECK(DrumKit::validate(kit));
        CHECK(DrumKit::openHatsClosed(kit, arpe::GrooveLibrary2::ticksPerBar(settings.meter), fill));
    });
    CHECK(bars == arpe::kDrumGrooveCount * arpe::kMeterCount * arpe::kSectionTypeCount * 12);
    CHECK(openHats > 0);
}

TEST_CASE("ghost notes and accents stay in their velocity ranges", "[band][drumkit]")
{
    int ghosts = 0;
    int accents = 0;
    forEachCorpusBar([&](const arpe::DrumSettings&, const BarContext& context, const KitBar& kit,
                         const arpe::DrumBar& notes, bool) {
        REQUIRE(notes.size() == kit.size());
        for (std::size_t index = 0; index < kit.size(); ++index)
        {
            if (context.sectionType == arpe::SectionType::Solo || context.sectionType == arpe::SectionType::PreChorus)
                continue;
            const bool opening = context.barInSection == 0 && kit[index].tick == 0;
            const auto type = opening ? VelocityClass::SectionCrash : arpe::DrumDynamics::classOf(kit[index].velocity);
            const int velocity = notes[index].velocity;
            if (type == VelocityClass::Ghost)
            {
                ++ghosts;
                CHECK(velocity >= 22);
                CHECK(velocity <= 42);
            }
            if (type == VelocityClass::Accent)
            {
                ++accents;
                CHECK(velocity >= 100);
                CHECK(velocity <= 118);
            }
            if (type == VelocityClass::Normal)
            {
                CHECK(velocity >= 60);
                CHECK(velocity <= 95);
            }
        }
    });
    CHECK(ghosts > 0);
    CHECK(accents > 0);

    const Variation opening{0.5f, 0.9f, false, false};
    const auto settings = settingsOf(arpe::DrumGroove::Rock, arpe::MeterKind::FourFour, 0.5f);
    arpe::DrumBar notes;
    arpe::DrumEngine::planBar(settings, contextOf(SectionType::Chorus, opening, 0), {}, kBar, notes);
    bool crash = false;
    for (const auto& note : notes)
        if (note.pitch == GmDrum::kCrash)
        {
            crash = true;
            CHECK(note.velocity >= 108);
            CHECK(note.velocity <= 120);
            CHECK(note.anchor);
        }
    CHECK(crash);
}

TEST_CASE("velocity, offsets and variations repeat exactly", "[band][drumkit]")
{
    for (int groove = 0; groove < arpe::kDrumGrooveCount; ++groove)
        for (const auto& variation : variations())
        {
            const auto settings =
                settingsOf(static_cast<arpe::DrumGroove>(groove), arpe::MeterKind::FourFour, variation.complexity);
            const auto context = contextOf(SectionType::Chorus, variation);
            arpe::DrumBar first;
            arpe::DrumBar second;
            arpe::DrumEngine::planBar(settings, context, {}, kBar, first);
            arpe::DrumEngine::planBar(settings, context, {}, kBar, second);
            REQUIRE(first.size() == second.size());
            for (std::size_t index = 0; index < first.size(); ++index)
            {
                CHECK(first[index].ppq == second[index].ppq);
                CHECK(first[index].pitch == second[index].pitch);
                CHECK(first[index].velocity == second[index].velocity);
                CHECK(first[index].offsetMs == second[index].offsetMs);
            }
        }

    for (int tick = 0; tick < 192; tick += 12)
        CHECK(arpe::DrumDynamics::velocity(VelocityClass::Normal, 0.8, 0.5f, 4, 2, tick, DrumLimb::LeftHand, 1.0f) ==
              arpe::DrumDynamics::velocity(VelocityClass::Normal, 0.8, 0.5f, 4, 2, tick, DrumLimb::LeftHand, 1.0f));
}

TEST_CASE("back-beat offsets equal the feel at humanize zero and other hits stay put", "[band][drumkit]")
{
    for (const float feel : {-20.0f, 15.0f})
    {
        auto settings = settingsOf(arpe::DrumGroove::Rock, arpe::MeterKind::FourFour, 0.5f);
        settings.feelMs = feel;
        settings.humanize = 0.0f;
        arpe::DrumBar notes;
        arpe::DrumEngine::planBar(settings, contextOf(SectionType::Verse, {0.5f, 0.5f, false, false}), {}, kBar, notes);
        int backBeats = 0;
        const double barStart = settings.meter.barStart(kBar);
        for (const auto& note : notes)
        {
            const int tick = static_cast<int>(std::lround((note.ppq - barStart) * DrumKit::kTicksPerQuarter));
            if (arpe::DrumDynamics::isBackBeat(note.pitch, tick) && !note.anchor)
            {
                ++backBeats;
                CHECK(note.offsetMs == feel);
            }
            else
                CHECK(note.offsetMs == 0.0f);
        }
        CHECK(backBeats == 2);
    }

    auto humanized = settingsOf(arpe::DrumGroove::Funk, arpe::MeterKind::FourFour, 1.0f);
    humanized.humanize = 1.0f;
    arpe::DrumBar notes;
    arpe::DrumEngine::planBar(humanized, contextOf(SectionType::Verse, {1.0f, 0.5f, false, false}), {}, kBar, notes);
    for (const auto& note : notes)
    {
        const double reach = arpe::DrumKit::isFoot(DrumKit::limbOf(note.pitch)) ? arpe::DrumDynamics::kFootOffsetMs
                                                                                : arpe::DrumDynamics::kHandOffsetMs;
        CHECK(std::abs(note.offsetMs) <= reach + 1.0e-6);
        if (note.anchor)
            CHECK(note.offsetMs == 0.0f);
    }
}

TEST_CASE("hi-hats swing while kicks and snares stay straight", "[band][drumkit]")
{
    auto straight = settingsOf(arpe::DrumGroove::Rock, arpe::MeterKind::FourFour, 0.5f);
    straight.humanize = 0.0f;
    auto swung = straight;
    swung.swing = 0.6;
    const auto context = contextOf(SectionType::Verse, {0.5f, 0.5f, false, false});
    arpe::DrumBar plain;
    arpe::DrumBar shifted;
    arpe::DrumEngine::planBar(straight, context, {}, kBar, plain);
    arpe::DrumEngine::planBar(swung, context, {}, kBar, shifted);
    REQUIRE(plain.size() == shifted.size());
    const double barStart = straight.meter.barStart(kBar);
    int moved = 0;
    for (std::size_t index = 0; index < plain.size(); ++index)
    {
        const double delta = shifted[index].ppq - plain[index].ppq;
        const auto pitch = plain[index].pitch;
        if (pitch == GmDrum::kClosedHat || pitch == GmDrum::kOpenHat)
        {
            const double inBeat = std::fmod(plain[index].ppq - barStart, 1.0);
            if (std::abs(inBeat - 0.5) < 1.0e-9)
            {
                ++moved;
                CHECK(std::abs(delta - 0.6 * 0.5 / 3.0) < 1.0e-9);
            }
        }
        else
            CHECK(delta == 0.0);
    }
    CHECK(moved == 4);
}

TEST_CASE("a flam adds a grace note before the main hit", "[band][drumkit]")
{
    CHECK(arpe::DrumDynamics::flamGraceTick(96, 120.0) == 94);
    CHECK(arpe::DrumDynamics::flamGraceTick(96, 40.0) == 95);
    CHECK(arpe::DrumDynamics::flamGraceTick(0, 120.0) == 0);
    KitBar bar;
    bar.push_back(hit(96, GmDrum::kSnare, 100));
    DrumKit::assignLimbs(bar);
    REQUIRE(arpe::DrumDynamics::addFlam(bar, 0, 120.0));
    REQUIRE(bar.size() == 2);
    CHECK(bar[1].tick < bar[0].tick);
    CHECK(bar[1].velocity == 70);
    CHECK(bar[1].limb == DrumLimb::RightHand);
    DrumKit::sortByTick(bar);
    CHECK(DrumKit::validate(bar));
}

TEST_CASE("the 2.0.0 drum signature is the neutral context", "[band][drumkit]")
{
    for (int groove = 0; groove < arpe::kDrumGrooveCount; ++groove)
        for (const auto meter : kMeters)
            for (std::int64_t bar = 0; bar < 16; ++bar)
            {
                const auto settings = settingsOf(static_cast<arpe::DrumGroove>(groove), meter, 0.7f);
                arpe::DrumBar legacy;
                arpe::DrumBar neutral;
                arpe::DrumEngine::planBar(settings, bar, legacy);
                arpe::DrumEngine::planBar(settings, BarContext{}, {}, bar, neutral);
                REQUIRE(legacy.size() == neutral.size());
                for (std::size_t index = 0; index < legacy.size(); ++index)
                {
                    CHECK(legacy[index].ppq == neutral[index].ppq);
                    CHECK(legacy[index].pitch == neutral[index].pitch);
                    CHECK(legacy[index].velocity == neutral[index].velocity);
                    CHECK(legacy[index].offsetMs == 0.0f);
                }
            }
}
