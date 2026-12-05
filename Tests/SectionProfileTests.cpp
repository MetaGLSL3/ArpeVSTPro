#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "Core/Improv/IntensityArc.h"
#include "Core/Song/SectionProfile.h"
#include "Core/Song/SongBuilder.h"
#include "PluginRig.h"

namespace
{
using arpe::PartId;
using arpe::PartPresence;
using arpe::SectionMatrix;
using arpe::SectionProfile;
using arpe::SectionType;
using arpe::SongPlan;
using arpe::SongSection;

constexpr int kRenderBars = 8;
constexpr float kRenderBpm = 120.0f;
constexpr double kBeatsPerBar = 4.0;
constexpr double kSecondsPerBar = kBeatsPerBar * 60.0 / kRenderBpm;
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 500;
constexpr std::int64_t kSamplesPerBar = static_cast<std::int64_t>(kSecondsPerBar * kSampleRate);
constexpr int kStepsPerBar = 16;
constexpr float kTolerance = 1.0e-5f;

constexpr std::array<SectionType, arpe::kSectionTypeCount> kSections{
    SectionType::Intro,  SectionType::Verse, SectionType::PreChorus, SectionType::Chorus,
    SectionType::Bridge, SectionType::Solo,  SectionType::Breakdown, SectionType::Outro};

constexpr std::array<PartId, arpe::kPartCount> kParts{PartId::Voices, PartId::Arp,  PartId::Improv,
                                                      PartId::Bass,   PartId::Comp, PartId::Drums};

constexpr std::array<int, arpe::kPartCount> kPartChannels{3, 1, 2, 4, 5, 10};

using BarCounts = std::array<std::array<int, arpe::kPartCount>, kRenderBars>;

juce::String partId(PartId part, arpe::PartField field)
{
    return arpe::ParameterIds::part(part, field);
}

int partOfChannel(int channel)
{
    for (std::size_t index = 0; index < kPartChannels.size(); ++index)
        if (kPartChannels[index] == channel)
            return static_cast<int>(index);
    return -1;
}

BarCounts renderSection(SectionType section, const SectionMatrix* matrix = nullptr)
{
    arpetest::PluginRig rig{kBlockSize, kSampleRate};
    rig.set(arpetest::Ids::bpm, kRenderBpm);
    rig.set(arpetest::Ids::voicesOn, 1.0f);
    rig.set(arpetest::Ids::arpOn, 1.0f);
    rig.set(arpetest::Ids::improvOn, 1.0f);
    for (const auto part : {PartId::Bass, PartId::Comp, PartId::Drums})
        rig.set(partId(part, arpe::PartField::Enabled), 1.0f);

    for (int bar = 0; bar < kRenderBars; ++bar)
    {
        for (const auto part : kParts)
        {
            const bool active = SectionProfile::partActive(section, part, bar, kRenderBars, matrix);
            rig.set(partId(part, arpe::PartField::Mute), active ? 0.0f : 1.0f);
        }
        rig.runSeconds(kSecondsPerBar, kBlockSize);
    }

    BarCounts counts{};
    for (const auto& event : rig.events)
    {
        const auto bar = event.sample / kSamplesPerBar;
        const int part = partOfChannel(event.channel);
        if (event.isNoteOn && bar < kRenderBars && part >= 0)
            ++counts[static_cast<std::size_t>(bar)][static_cast<std::size_t>(part)];
    }
    return counts;
}

int totalOf(const BarCounts& counts, PartId part)
{
    int total = 0;
    for (const auto& bar : counts)
        total += bar[arpe::indexOf(part)];
    return total;
}

std::unique_ptr<SongPlan> planOf(std::vector<SongSection> sections)
{
    auto plan = std::make_unique<SongPlan>();
    SectionProfile::assignIntensities(sections);
    for (const auto& section : sections)
        plan->sections.push_back(section);
    return plan;
}

SongSection sectionOf(SectionType type, int bars)
{
    SongSection section{};
    section.type = type;
    section.bars = static_cast<std::uint16_t>(bars);
    return section;
}

std::vector<float> intensitiesOver(const SongPlan& plan, int firstBar, int bars)
{
    std::vector<float> values;
    for (int bar = firstBar; bar < firstBar + bars; ++bar)
        for (int step = 0; step < kStepsPerBar; ++step)
            values.push_back(SectionProfile::intensityAt(plan, bar, step * kBeatsPerBar / kStepsPerBar, kBeatsPerBar));
    return values;
}

float jumpLimit(SectionType into, bool rising)
{
    if (into == SectionType::Chorus && rising)
        return SectionProfile::kMaximumJumpIntoChorus;
    if (into == SectionType::Breakdown && !rising)
        return SectionProfile::kMaximumDropIntoBreakdown;
    return SectionProfile::kMaximumJump;
}
}

TEST_CASE("the profile table encodes the section rows", "[song][profile]")
{
    using P = PartPresence;
    const std::map<SectionType, std::array<P, arpe::kPartCount>> expected{
        {SectionType::Intro, {P::On, P::On, P::Off, P::EntersHalfway, P::On, P::On}},
        {SectionType::Verse, {P::On, P::FollowSetting, P::Off, P::On, P::On, P::On}},
        {SectionType::PreChorus, {P::On, P::On, P::Off, P::On, P::On, P::On}},
        {SectionType::Chorus, {P::On, P::On, P::Off, P::On, P::On, P::On}},
        {SectionType::Bridge, {P::On, P::Off, P::Off, P::On, P::On, P::On}},
        {SectionType::Solo, {P::On, P::Off, P::On, P::On, P::On, P::On}},
        {SectionType::Breakdown, {P::On, P::Off, P::Off, P::EntersHalfway, P::Off, P::On}},
        {SectionType::Outro, {P::On, P::Off, P::Off, P::On, P::On, P::On}}};
    for (const auto& [section, parts] : expected)
        CHECK(SectionProfile::row(section).parts == parts);

    static_assert(std::is_trivially_copyable_v<arpe::SectionProfileRow>);
    CHECK(SectionProfile::row(SectionType::Chorus).topVoiceLift == 12);
    CHECK(SectionProfile::row(SectionType::Chorus).arpRateFactor == 2);
    CHECK(SectionProfile::row(SectionType::PreChorus).arpDoubleRateBarsBeforeEnd == 1);
    CHECK(SectionProfile::row(SectionType::PreChorus).snareBuildBars == 2);
    CHECK(SectionProfile::row(SectionType::Breakdown).softVoices);
    CHECK(SectionProfile::row(SectionType::Chorus).bass == arpe::BassFigure::Eighths);
    CHECK(SectionProfile::row(SectionType::Bridge).bass == arpe::BassFigure::RootPedal);
    CHECK(SectionProfile::row(SectionType::Bridge).drums == arpe::DrumFeel::HalfTime);
    CHECK(SectionProfile::row(SectionType::Intro).comp == arpe::CompFeel::Light);
    CHECK(SectionProfile::row(SectionType::Outro).drums == arpe::DrumFeel::ThinOut);

    CHECK(SectionProfile::grooveAt(SectionType::Intro, 0, kRenderBars) == arpe::GrooveLetter::C);
    CHECK(SectionProfile::grooveAt(SectionType::Chorus, 7, kRenderBars) == arpe::GrooveLetter::B);
    CHECK(SectionProfile::grooveAt(SectionType::PreChorus, 5, kRenderBars) == arpe::GrooveLetter::A);
    CHECK(SectionProfile::grooveAt(SectionType::PreChorus, 6, kRenderBars) == arpe::GrooveLetter::D);
    CHECK(SectionProfile::grooveAt(SectionType::Outro, 3, kRenderBars) == arpe::GrooveLetter::A);
    CHECK(SectionProfile::grooveAt(SectionType::Outro, 4, kRenderBars) == arpe::GrooveLetter::C);
}

TEST_CASE("entry bars follow the fractions and improv plays only in the solo", "[song][profile]")
{
    for (const int bars : {2, 4, 7, 8, 16})
        for (int bar = 0; bar < bars; ++bar)
        {
            CHECK(SectionProfile::partActive(SectionType::Intro, PartId::Bass, bar, bars) == (bar >= bars / 2));
            CHECK(SectionProfile::partActive(SectionType::Breakdown, PartId::Bass, bar, bars) == (bar >= bars / 2));
            CHECK(SectionProfile::partActive(SectionType::Verse, PartId::Bass, bar, bars));
        }

    for (const auto section : kSections)
        CHECK(SectionProfile::partActive(section, PartId::Improv, 0, kRenderBars) == (section == SectionType::Solo));
}

TEST_CASE("the section matrix overrides the profile and round-trips as text", "[song][profile]")
{
    SectionMatrix matrix;
    CHECK(matrix.isDefault());
    CHECK(matrix.toString().size() == SectionMatrix::kCellCount);
    CHECK(SectionMatrix::fromString("") == matrix);
    CHECK(SectionMatrix::fromString(matrix.toString()) == matrix);
    CHECK_FALSE(SectionMatrix::fromString("01"));
    CHECK_FALSE(SectionMatrix::fromString(std::string(SectionMatrix::kCellCount, 'x')));

    matrix.set(SectionType::Chorus, PartId::Improv, true);
    matrix.set(SectionType::Verse, PartId::Drums, false);
    CHECK_FALSE(matrix.isDefault());
    CHECK(matrix.overrides(SectionType::Chorus, PartId::Improv));
    const auto parsed = SectionMatrix::fromString(matrix.toString());
    REQUIRE(parsed);
    CHECK(*parsed == matrix);

    CHECK(SectionProfile::partActive(SectionType::Chorus, PartId::Improv, 0, kRenderBars, &matrix));
    CHECK_FALSE(SectionProfile::partActive(SectionType::Verse, PartId::Drums, 0, kRenderBars, &matrix));
    CHECK_FALSE(SectionProfile::partActive(SectionType::Intro, PartId::Bass, 0, kRenderBars, &matrix));
    CHECK(SectionProfile::partActive(SectionType::Intro, PartId::Bass, 4, kRenderBars, &matrix));
}

TEST_CASE("the parts that play in a rendered section match the table", "[song][profile]")
{
    for (const auto section : kSections)
    {
        const auto counts = renderSection(section);
        for (const auto part : kParts)
        {
            INFO("section " << static_cast<int>(section) << " part " << static_cast<int>(part));
            for (int bar = 0; bar < kRenderBars; ++bar)
                if (!SectionProfile::partActive(section, part, bar, kRenderBars))
                    CHECK(counts[static_cast<std::size_t>(bar)][arpe::indexOf(part)] == 0);
            CHECK((totalOf(counts, part) > 0) == SectionProfile::defaultActive(section, part));
        }
    }
}

TEST_CASE("an intro of eight bars brings the bass in at bar four", "[song][profile]")
{
    const auto counts = renderSection(SectionType::Intro);
    const auto bass = arpe::indexOf(PartId::Bass);
    for (int bar = 0; bar < kRenderBars; ++bar)
    {
        INFO("bar " << bar);
        if (bar < kRenderBars / 2)
            CHECK(counts[static_cast<std::size_t>(bar)][bass] == 0);
        else
            CHECK(counts[static_cast<std::size_t>(bar)][bass] > 0);
    }
}

TEST_CASE("the matrix turns the improv part on in a chorus", "[song][profile]")
{
    CHECK(totalOf(renderSection(SectionType::Chorus), PartId::Improv) == 0);
    SectionMatrix matrix;
    matrix.set(SectionType::Chorus, PartId::Improv, true);
    CHECK(totalOf(renderSection(SectionType::Chorus, &matrix), PartId::Improv) > 0);
}

TEST_CASE("the pre-chorus rises and the outro falls", "[song][profile]")
{
    constexpr int kBars = 8;
    const auto plan = planOf({sectionOf(SectionType::Verse, kBars), sectionOf(SectionType::PreChorus, kBars),
                              sectionOf(SectionType::Chorus, kBars), sectionOf(SectionType::Outro, kBars)});

    const auto rising = intensitiesOver(*plan, kBars, kBars);
    for (std::size_t index = 1; index < rising.size(); ++index)
        CHECK(rising[index] >= rising[index - 1]);
    CHECK(std::abs(rising.front() - 0.55f) < kTolerance);

    const auto falling = intensitiesOver(*plan, 3 * kBars, kBars);
    for (std::size_t index = 1; index < falling.size(); ++index)
        CHECK(falling[index] <= falling[index - 1]);
    CHECK(std::abs(SectionProfile::intensityAt(*plan, 4 * kBars, 0.0, kBeatsPerBar) - 0.10f) < kTolerance);
}

TEST_CASE("intensity never jumps beyond the limits between sections", "[song][profile]")
{
    for (const auto form : {arpe::SongForm::VerseChorus, arpe::SongForm::VerseChorusBridge, arpe::SongForm::Aaba})
        for (const bool extras : {false, true})
        {
            arpe::SongInputs inputs;
            inputs.settings.form = form;
            inputs.settings.preChorus = extras;
            inputs.settings.breakdown = extras;
            inputs.settings.solos = extras ? 1 : 0;
            auto plan = std::make_unique<SongPlan>();
            arpe::SongBuilder::build(inputs, *plan);
            const auto& sections = plan->sections;
            REQUIRE(sections.size() > 0);
            for (std::size_t index = 0; index < sections.size(); ++index)
            {
                const auto& profile = SectionProfile::row(sections[index].type);
                CHECK(std::abs(sections[index].intensityEnd - profile.intensityEnd) < kTolerance);
                if (index == 0)
                    continue;
                const float previous = sections[index - 1].intensityEnd;
                const float start = sections[index].intensityStart;
                CHECK(std::abs(start - previous) <= jumpLimit(sections[index].type, start > previous) + kTolerance);
            }
        }

    const auto plan = planOf({sectionOf(SectionType::Chorus, 4), sectionOf(SectionType::Bridge, 4),
                              sectionOf(SectionType::Chorus, 4), sectionOf(SectionType::Breakdown, 4)});
    CHECK(std::abs(plan->sections[1].intensityStart - (0.95f - SectionProfile::kMaximumJump)) < kTolerance);
    CHECK(std::abs(plan->sections[3].intensityStart - (0.95f - SectionProfile::kMaximumDropIntoBreakdown)) <
          kTolerance);
}

TEST_CASE("the solo shapes the improvisation intensity with the build curve", "[song][profile]")
{
    constexpr int kBars = 8;
    const auto plan = planOf({sectionOf(SectionType::Verse, kBars), sectionOf(SectionType::Solo, kBars)});
    const auto& solo = plan->sections[1];
    for (int bar = 0; bar < kBars; ++bar)
    {
        const double fraction = static_cast<double>(bar) / kBars;
        const double shape = (arpe::IntensityArc::buildCurve(fraction) - arpe::IntensityArc::kBuildStart) /
                             (arpe::IntensityArc::kBuildPeak - arpe::IntensityArc::kBuildStart);
        const float expected =
            solo.intensityStart + static_cast<float>(shape) * (solo.intensityEnd - solo.intensityStart);
        CHECK(std::abs(SectionProfile::improvIntensityAt(*plan, kBars + bar, 0.0, kBeatsPerBar) - expected) <
              kTolerance);
    }
    CHECK(SectionProfile::improvIntensityAt(*plan, 0, 0.0, kBeatsPerBar) ==
          SectionProfile::intensityAt(*plan, 0, 0.0, kBeatsPerBar));
}
