#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongTemplates.h"
#include "Core/Theory/ProgressionScript.h"
#include "Core/Theory/Scale.h"

namespace
{
using arpe::ChordQuality;
using arpe::ImprovStyle;
using arpe::SectionType;
using arpe::SongKey;
using arpe::SongMode;
using arpe::SongTemplates;

constexpr int kSeedCount = 100;
constexpr double kMinimumSeedChange = 0.3;
constexpr double kTolerance = 1.0e-4;
constexpr int kTonic = 0;
constexpr int kBeatsPerChordUnit = 2;
constexpr std::uint8_t kRootA = 9;

struct Allowed
{
    int root;
    ChordQuality quality;
};

constexpr std::array<Allowed, 10> kChromaticChords{{
    {10, ChordQuality::Major},
    {8, ChordQuality::Major},
    {3, ChordQuality::Major},
    {2, ChordQuality::Dominant7},
    {4, ChordQuality::Dominant7},
    {5, ChordQuality::Minor},
    {5, ChordQuality::Minor7},
    {1, ChordQuality::Dominant7},
    {0, ChordQuality::Dominant7},
    {5, ChordQuality::Dominant7},
}};

constexpr int kTritoneRoot = 1;
constexpr int kBluesTonicIndex = 8;
constexpr int kBluesSubdominantIndex = 9;

ImprovStyle styleAt(int index)
{
    return static_cast<ImprovStyle>(index);
}

SectionType sectionAt(int index)
{
    return static_cast<SectionType>(index);
}

bool isDiatonicInMajor(const arpe::Chord& chord)
{
    const auto major = arpe::diatonicChords(SongKey{0, SongMode::Major});
    const auto mask = arpe::songKeyScaleMask(SongKey{0, SongMode::Major});
    for (const auto& diatonic : major)
        if (diatonic.root == chord.root)
            return (arpe::pitchClassMask(chord) & ~mask) == 0;
    return false;
}

bool isAllowedChromatic(const arpe::Chord& chord, ImprovStyle style)
{
    for (std::size_t index = 0; index < kChromaticChords.size(); ++index)
    {
        const auto& allowed = kChromaticChords[index];
        const bool bluesOnly = index == kBluesTonicIndex || index == kBluesSubdominantIndex;
        if (bluesOnly && style != ImprovStyle::Blues)
            continue;
        if (allowed.root == chord.root && allowed.quality == chord.quality)
            return true;
    }
    return false;
}

std::vector<std::pair<int, ChordQuality>> rootsAndQualities(const std::vector<arpe::ChordSlot>& slots)
{
    std::vector<std::pair<int, ChordQuality>> result;
    for (const auto& slot : slots)
        result.emplace_back(slot.chord.root, slot.chord.quality);
    return result;
}

double totalBeats(const std::vector<arpe::ChordSlot>& slots)
{
    double total = 0.0;
    for (const auto& slot : slots)
        total += static_cast<double>(slot.lengthInBeats);
    return total;
}
}

TEST_CASE("every style and section has templates that parse and hold 1 to 8 chords", "[song][templates]")
{
    int cells = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int section = 0; section < arpe::kSectionTypeCount; ++section)
        {
            const int count = SongTemplates::variantCount(styleAt(style), sectionAt(section));
            CHECK(count >= SongTemplates::kMaximumVariants);
            ++cells;
            const int scripts =
                count +
                (sectionAt(section) == SectionType::Chorus && SongTemplates::hasFinalChorus(styleAt(style)) ? 1 : 0);
            for (int variant = 0; variant < scripts; ++variant)
            {
                const auto script = SongTemplates::script(styleAt(style), sectionAt(section), variant);
                INFO("style " << style << " section " << section << " variant " << variant << ": "
                              << std::string(script));
                const auto parsed = arpe::ProgressionScript::parse(SongTemplates::parseableScript(script));
                REQUIRE_FALSE(parsed.error.has_value());
                const auto chords = SongTemplates::templateChords(script);
                CHECK(static_cast<int>(chords.size()) >= SongTemplates::kMinimumChords);
                CHECK(static_cast<int>(chords.size()) <= SongTemplates::kMaximumChords);
                for (std::size_t index = 0; index < chords.size(); ++index)
                {
                    const auto& chord = chords[index].chord;
                    INFO("chord " << index);
                    CHECK((isDiatonicInMajor(chord) || isAllowedChromatic(chord, styleAt(style))));
                    if (chord.root == kTritoneRoot && chord.quality == ChordQuality::Dominant7)
                    {
                        REQUIRE(index + 1 < chords.size());
                        CHECK(chords[index + 1].chord.root == kTonic);
                    }
                    const auto beats = static_cast<int>(chords[index].lengthInBeats);
                    CHECK(static_cast<float>(beats) == chords[index].lengthInBeats);
                    CHECK(beats % kBeatsPerChordUnit == 0);
                }
            }
        }
    CHECK(cells * SongTemplates::kMaximumVariants == 192);
}

TEST_CASE("intros start on the tonic and outros end on the tonic in every mode", "[song][templates]")
{
    constexpr std::array<SongMode, arpe::kSongModeCount> kModes{SongMode::Major, SongMode::Minor, SongMode::Dorian,
                                                                SongMode::Mixolydian};
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (const auto mode : kModes)
            for (int variant = 0; variant < SongTemplates::kMaximumVariants; ++variant)
            {
                INFO("style " << style << " variant " << variant);
                const SongKey key{kRootA, mode};
                const auto intro = SongTemplates::inKey(
                    SongTemplates::templateChords(SongTemplates::script(styleAt(style), SectionType::Intro, variant)),
                    key);
                const auto outro = SongTemplates::inKey(
                    SongTemplates::templateChords(SongTemplates::script(styleAt(style), SectionType::Outro, variant)),
                    key);
                REQUIRE_FALSE(intro.empty());
                REQUIRE_FALSE(outro.empty());
                CHECK(intro.front().chord.root == kRootA);
                CHECK(outro.back().chord.root == kRootA);
            }
}

TEST_CASE("the pop templates are the pinned table", "[song][templates]")
{
    const std::array<std::pair<const char*, const char*>, arpe::kSectionTypeCount> kPop{{
        {"I IV I V", "I"},
        {"I V vi IV", "vi IV I V"},
        {"ii IV V V", "IV V vi V"},
        {"IV I V vi", "I V vi IV"},
        {"vi V IV V", "IV iii vi V"},
        {"I V vi IV", "vi IV I V"},
        {"vi", "I"},
        {"IV I", "I"},
    }};
    for (int section = 0; section < arpe::kSectionTypeCount; ++section)
    {
        INFO("section " << section);
        CHECK(SongTemplates::variantCount(ImprovStyle::Pop, sectionAt(section)) == 2);
        CHECK(SongTemplates::script(ImprovStyle::Pop, sectionAt(section), 0) ==
              kPop[static_cast<std::size_t>(section)].first);
        CHECK(SongTemplates::script(ImprovStyle::Pop, sectionAt(section), 1) ==
              kPop[static_cast<std::size_t>(section)].second);
    }
}

TEST_CASE("the blues verse and chorus are twelve-bar blues and the other sections use I7 IV7 V7", "[song][templates]")
{
    const arpe::Meter fourFour{};
    for (const auto section : {SectionType::Verse, SectionType::Chorus})
        for (int variant = 0; variant < SongTemplates::kMaximumVariants; ++variant)
        {
            const auto chords =
                SongTemplates::templateChords(SongTemplates::script(ImprovStyle::Blues, section, variant));
            CHECK(std::abs(totalBeats(chords) - 12.0 * fourFour.beatsPerBar()) < kTolerance);
            CHECK(chords.front().chord.root == kTonic);
            CHECK(chords.front().chord.quality == ChordQuality::Dominant7);
        }

    const std::set<std::string> kShortScripts{"I7 IV7", "I7", "V7 IV7", "I7:8"};
    for (int section = 0; section < arpe::kSectionTypeCount; ++section)
    {
        const auto type = sectionAt(section);
        if (type == SectionType::Verse || type == SectionType::Chorus)
            continue;
        for (int variant = 0; variant < SongTemplates::kMaximumVariants; ++variant)
            CHECK(kShortScripts.count(std::string(SongTemplates::script(ImprovStyle::Blues, type, variant))) == 1);
    }
}

TEST_CASE("minor modes read the templates with the natural minor degrees", "[song][templates]")
{
    const SongKey aMinor{kRootA, SongMode::Minor};
    const auto render = [&aMinor](const char* script) {
        return rootsAndQualities(SongTemplates::inKey(SongTemplates::templateChords(script), aMinor));
    };
    using Pair = std::pair<int, ChordQuality>;
    CHECK(render("I bVI bIII bVII") ==
          std::vector<Pair>{
              {9, ChordQuality::Minor}, {5, ChordQuality::Major}, {0, ChordQuality::Major}, {7, ChordQuality::Major}});
    CHECK(render("I IV V I") ==
          std::vector<Pair>{
              {9, ChordQuality::Minor}, {2, ChordQuality::Minor}, {4, ChordQuality::Minor}, {9, ChordQuality::Minor}});
    CHECK(render("I bVII bVI bVII") ==
          std::vector<Pair>{
              {9, ChordQuality::Minor}, {7, ChordQuality::Major}, {5, ChordQuality::Major}, {7, ChordQuality::Major}});

    std::set<std::string> scripts;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int section = 0; section < arpe::kSectionTypeCount; ++section)
            for (int variant = 0; variant < SongTemplates::kMaximumVariants; ++variant)
                scripts.insert(std::string(SongTemplates::script(styleAt(style), sectionAt(section), variant)));
    CHECK(scripts.count("I bVI bIII bVII") == 1);
    CHECK(scripts.count("I IV V I") == 1);
    CHECK(scripts.count("I bVII bVI bVII") == 1);

    const auto major = rootsAndQualities(
        SongTemplates::inKey(SongTemplates::templateChords("Imaj7 ii7 V7"), SongKey{0, SongMode::Major}));
    CHECK(major ==
          std::vector<Pair>{{0, ChordQuality::Major7}, {2, ChordQuality::Minor7}, {7, ChordQuality::Dominant7}});
    const auto dorian = rootsAndQualities(
        SongTemplates::inKey(SongTemplates::templateChords("Imaj7 IV V7"), SongKey{2, SongMode::Dorian}));
    CHECK(dorian == std::vector<Pair>{{2, ChordQuality::Minor7}, {7, ChordQuality::Major}, {9, ChordQuality::Minor7}});
}

TEST_CASE("every style has a distinct chorus cycle", "[song][templates]")
{
    std::set<std::pair<std::string, std::string>> choruses;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        CHECK(choruses
                  .insert({std::string(SongTemplates::script(styleAt(style), SectionType::Chorus, 0)),
                           std::string(SongTemplates::script(styleAt(style), SectionType::Chorus, 1))})
                  .second);
}

TEST_CASE("repeated sections share a variant and the seed changes the variant", "[song][templates]")
{
    constexpr int kRepeats = 4;
    int pairs = 0;
    int changed = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int section = 0; section < arpe::kSectionTypeCount; ++section)
            for (std::uint64_t seed = 0; seed < kSeedCount; ++seed)
            {
                const auto type = sectionAt(section);
                const int first = SongTemplates::pick(styleAt(style), type, 0, seed, kRepeats);
                CHECK(first < SongTemplates::variantCount(styleAt(style), type));
                if (type != SectionType::Chorus)
                    for (int repeat = 1; repeat < kRepeats; ++repeat)
                        CHECK(SongTemplates::pick(styleAt(style), type, repeat, seed, kRepeats) == first);
                ++pairs;
                changed += SongTemplates::pick(styleAt(style), type, 0, seed + 1, kRepeats) != first ? 1 : 0;
            }
    CHECK(static_cast<double>(changed) >= kMinimumSeedChange * pairs);

    const arpe::Meter meter{};
    const SongKey key{0, SongMode::Major};
    const auto firstVerse =
        SongTemplates::sectionChords(ImprovStyle::Pop, SectionType::Verse,
                                     SongTemplates::pick(ImprovStyle::Pop, SectionType::Verse, 0, 7, 2), key, 8, meter);
    const auto secondVerse =
        SongTemplates::sectionChords(ImprovStyle::Pop, SectionType::Verse,
                                     SongTemplates::pick(ImprovStyle::Pop, SectionType::Verse, 1, 7, 2), key, 8, meter);
    CHECK(rootsAndQualities(firstVerse) == rootsAndQualities(secondVerse));
}

TEST_CASE("the last chorus uses the final chorus variant when the style has one", "[song][templates]")
{
    constexpr int kChoruses = 3;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        const auto current = styleAt(style);
        const int last = SongTemplates::pick(current, SectionType::Chorus, kChoruses - 1, 1, kChoruses);
        const int first = SongTemplates::pick(current, SectionType::Chorus, 0, 1, kChoruses);
        CHECK(SongTemplates::pick(current, SectionType::Chorus, 1, 1, kChoruses) == first);
        if (SongTemplates::hasFinalChorus(current))
            CHECK(last == SongTemplates::finalChorusVariant(current));
        else
            CHECK(last == first);
    }
    CHECK(SongTemplates::hasFinalChorus(ImprovStyle::Bebop));
    CHECK_FALSE(SongTemplates::hasFinalChorus(ImprovStyle::Pop));
}

TEST_CASE("section chords repeat or truncate the template to the exact section length", "[song][templates]")
{
    const arpe::Meter fourFour{};
    const SongKey key{0, SongMode::Major};
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int section = 0; section < arpe::kSectionTypeCount; ++section)
            for (const int bars : {2, 4, 6, 8, 12, 16, 32})
            {
                INFO("style " << style << " section " << section << " bars " << bars);
                const auto chords =
                    SongTemplates::sectionChords(styleAt(style), sectionAt(section), 0, key, bars, fourFour);
                CHECK(std::abs(totalBeats(chords) - bars * fourFour.beatsPerBar()) < kTolerance);
                for (const auto& slot : chords)
                    CHECK(slot.lengthInBeats > 0.0f);
            }

    const auto cut = SongTemplates::sectionChords(ImprovStyle::Pop, SectionType::Verse, 0, key, 3, fourFour);
    CHECK(rootsAndQualities(cut).size() == 3);
    const auto longer = SongTemplates::sectionChords(ImprovStyle::Pop, SectionType::Verse, 0, key, 6, fourFour);
    REQUIRE(longer.size() == 6);
    CHECK(longer[4].chord == longer[0].chord);

    const auto threeFour = SongTemplates::sectionChords(ImprovStyle::Pop, SectionType::Verse, 0, key, 2,
                                                        arpe::Meter{arpe::MeterKind::ThreeFour});
    REQUIRE(threeFour.size() == 2);
    CHECK(threeFour[0].lengthInBeats == 4.0f);
    CHECK(threeFour[1].lengthInBeats == 2.0f);
}

namespace
{
using arpe::FitStatus;
using arpe::SongBuilder;
using arpe::SongForm;
using arpe::SongPlan;
using arpe::SongSection;
using arpe::SongSettings;

std::vector<SectionType> typesOf(const std::vector<SongSection>& sections)
{
    std::vector<SectionType> types;
    for (const auto& section : sections)
        types.push_back(section.type);
    return types;
}

std::vector<SectionType> typesOf(const SongPlan& plan)
{
    return typesOf(std::vector<SongSection>(plan.sections.begin(), plan.sections.end()));
}

std::unique_ptr<SongPlan> planOf(const arpe::SongInputs& inputs)
{
    auto plan = std::make_unique<SongPlan>();
    SongBuilder::build(inputs, *plan);
    return plan;
}

bool sameSection(const SongSection& a, const SongSection& b)
{
    return a.type == b.type && a.bars == b.bars && a.repeatIndex == b.repeatIndex &&
           a.intensityStart == b.intensityStart && a.intensityEnd == b.intensityEnd &&
           a.transitionOut == b.transitionOut && a.keyShift == b.keyShift;
}

bool sameChord(const arpe::SongChord& a, const arpe::SongChord& b)
{
    return a.chord == b.chord && a.startBar == b.startBar && a.startBeat == b.startBeat &&
           a.lengthInBeats == b.lengthInBeats && a.sectionIndex == b.sectionIndex && a.key == b.key &&
           a.scale == b.scale;
}

bool samePlan(const SongPlan& a, const SongPlan& b)
{
    if (a.sections.size() != b.sections.size() || a.chords.size() != b.chords.size() || a.totalBars != b.totalBars ||
        a.targetBars != b.targetBars || a.fitStatus != b.fitStatus || !(a.key == b.key))
        return false;
    for (std::size_t index = 0; index < a.sections.size(); ++index)
        if (!sameSection(a.sections[index], b.sections[index]))
            return false;
    for (std::size_t index = 0; index < a.chords.size(); ++index)
        if (!sameChord(a.chords[index], b.chords[index]))
            return false;
    return true;
}

bool atLimit(const SongSection& section, bool lengthening)
{
    const auto limits = SongBuilder::limitsOf(section.type);
    return lengthening ? section.bars >= limits.maximum : section.bars <= limits.minimum;
}
}

TEST_CASE("default song settings give 90 bars fitted and 64 bars unfitted", "[song][builder]")
{
    arpe::SongInputs inputs;
    CHECK(SongBuilder::barsOfSeconds(180.0, 120.0, arpe::Meter{}) == 90);
    auto plan = planOf(inputs);
    CHECK(plan->totalBars == 90);
    CHECK(plan->targetBars == 90);
    CHECK(plan->fitStatus == FitStatus::Fitted);

    inputs.settings.fit = false;
    plan = planOf(inputs);
    CHECK(plan->totalBars == 4 + 2 * 8 + 3 * 8 + 8 + 8 + 4);
    CHECK(plan->fitStatus == FitStatus::Exact);

    inputs.settings.lengthUnit = arpe::SongLengthUnit::Bars;
    inputs.settings.barsTarget = 120;
    inputs.settings.fit = true;
    CHECK(planOf(inputs)->totalBars == 120);
}

TEST_CASE("fitting reaches the target within one bar or reports every section at a limit", "[song][builder]")
{
    const std::array<arpe::MeterKind, 3> kMeters{arpe::MeterKind::FourFour, arpe::MeterKind::ThreeFour,
                                                 arpe::MeterKind::SixEight};
    for (const double bpm : {60.0, 90.0, 120.0, 140.0, 180.0})
        for (const auto kind : kMeters)
            for (const int seconds : {60, 120, 180, 240, 300})
            {
                INFO("bpm " << bpm << " meter " << static_cast<int>(kind) << " seconds " << seconds);
                arpe::SongInputs inputs;
                inputs.bpm = bpm;
                inputs.meter = arpe::Meter{kind};
                inputs.settings.seconds = seconds;
                const auto plan = planOf(inputs);
                const int target = SongBuilder::barsOfSeconds(seconds, bpm, inputs.meter);
                const int difference = static_cast<int>(plan->totalBars) - target;
                if (plan->fitStatus == FitStatus::Unreachable)
                {
                    for (const auto& section : plan->sections)
                        CHECK(atLimit(section, difference < 0));
                }
                else
                {
                    CHECK(std::abs(difference) <= 1);
                }
                for (const auto& section : plan->sections)
                {
                    const auto limits = SongBuilder::limitsOf(section.type);
                    CHECK(section.bars >= limits.minimum);
                    CHECK(section.bars <= limits.maximum);
                    if (section.type != SectionType::Outro)
                        CHECK(section.bars % 2 == 0);
                }
            }
}

TEST_CASE("the verse-chorus and verse-chorus-bridge sequences follow the counts", "[song][builder]")
{
    SongSettings settings;
    settings.form = SongForm::VerseChorus;
    settings.verses = 2;
    settings.choruses = 3;
    settings.solos = 1;
    CHECK(typesOf(SongBuilder::sequence(settings)) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Chorus, SectionType::Verse,
                                   SectionType::Chorus, SectionType::Solo, SectionType::Chorus, SectionType::Outro});

    settings.form = SongForm::VerseChorusBridge;
    settings.choruses = 2;
    settings.bridges = 1;
    CHECK(typesOf(SongBuilder::sequence(settings)) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Chorus, SectionType::Verse,
                                   SectionType::Chorus, SectionType::Bridge, SectionType::Solo, SectionType::Outro});

    settings.choruses = 1;
    settings.solos = 0;
    settings.preChorus = true;
    CHECK(typesOf(SongBuilder::sequence(settings)) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::PreChorus, SectionType::Chorus,
                                   SectionType::Bridge, SectionType::Verse, SectionType::PreChorus,
                                   SectionType::Outro});

    settings.preChorus = false;
    settings.choruses = 4;
    settings.bridges = 2;
    settings.breakdown = true;
    CHECK(typesOf(SongBuilder::sequence(settings)) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Chorus, SectionType::Verse,
                                   SectionType::Chorus, SectionType::Bridge, SectionType::Breakdown,
                                   SectionType::Chorus, SectionType::Bridge, SectionType::Chorus, SectionType::Outro});

    settings.form = SongForm::VerseChorus;
    settings.bridges = 0;
    settings.choruses = 2;
    CHECK(typesOf(SongBuilder::sequence(settings)) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Chorus, SectionType::Verse,
                                   SectionType::Chorus, SectionType::Breakdown, SectionType::Outro});
}

TEST_CASE("the AABA, blues and custom forms follow their rules", "[song][builder]")
{
    SongSettings settings;
    settings.form = SongForm::Aaba;
    settings.verses = 4;
    settings.solos = 1;
    const auto aaba = SongBuilder::sequence(settings);
    CHECK(typesOf(aaba) == std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Verse,
                                                    SectionType::Bridge, SectionType::Verse, SectionType::Verse,
                                                    SectionType::Solo, SectionType::Bridge, SectionType::Verse,
                                                    SectionType::Outro});
    settings.verses = 3;
    settings.solos = 0;
    CHECK(SongBuilder::totalBars(SongBuilder::sequence(settings)) == 4 + 32 + 4);

    settings.form = SongForm::TwelveBarBlues;
    settings.verses = 2;
    settings.choruses = 2;
    settings.solos = 2;
    const auto blues = SongBuilder::sequence(settings);
    CHECK(typesOf(blues) == std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Chorus,
                                                     SectionType::Verse, SectionType::Solo, SectionType::Solo,
                                                     SectionType::Chorus, SectionType::Outro});
    for (const auto& section : blues)
        if (section.type != SectionType::Intro && section.type != SectionType::Outro)
            CHECK(section.bars == SongBuilder::kBluesChorusBars);
    auto fitted = blues;
    CHECK(SongBuilder::fit(fitted, 120, SongForm::TwelveBarBlues) != FitStatus::Exact);
    for (std::size_t index = 0; index < fitted.size(); ++index)
        if (fitted[index].type != SectionType::Intro && fitted[index].type != SectionType::Outro)
            CHECK(fitted[index].bars == SongBuilder::kBluesChorusBars);

    settings.form = SongForm::Custom;
    CHECK(typesOf(SongBuilder::sequence(settings, {"A", "a", "B", "C", "Solo", "OUTRO", "other", "PreChorus"})) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Verse, SectionType::Chorus,
                                   SectionType::Bridge, SectionType::Solo, SectionType::Outro, SectionType::Verse,
                                   SectionType::PreChorus, SectionType::Outro});
}

TEST_CASE("sections with a count or a length of zero are removed from the sequence", "[song][builder]")
{
    SongSettings settings;
    settings.introBars = 0;
    settings.outroBars = 0;
    settings.verses = 0;
    settings.choruses = 0;
    settings.bridges = 0;
    settings.solos = 0;
    CHECK(SongBuilder::sequence(settings).empty());

    settings.choruses = 2;
    const auto sections = SongBuilder::sequence(settings);
    CHECK(typesOf(sections) == std::vector<SectionType>{SectionType::Chorus, SectionType::Chorus});
    CHECK(sections[0].repeatIndex == 0);
    CHECK(sections[1].repeatIndex == 1);

    settings.form = SongForm::Custom;
    std::vector<std::string> longForm(static_cast<std::size_t>(arpe::kMaxSongSections) + 10, "Verse");
    CHECK(static_cast<int>(SongBuilder::sequence(settings, longForm).size()) <= arpe::kMaxSongSections);
}

TEST_CASE("the song plan is deterministic and a 20-minute song fits the bar limit", "[song][builder]")
{
    arpe::SongInputs inputs;
    inputs.settings.seed = 99;
    const auto first = planOf(inputs);
    const auto second = planOf(inputs);
    CHECK(samePlan(*first, *second));
    inputs.settings.seed = 100;
    CHECK_FALSE(samePlan(*first, *planOf(inputs)));
    inputs.settings.seed = 99;

    inputs.settings.seconds = SongSettings::kMaximumSeconds;
    inputs.bpm = 240.0;
    inputs.meter = arpe::Meter{arpe::MeterKind::TwoFour};
    inputs.settings.verses = SongSettings::kMaximumVerses;
    inputs.settings.choruses = SongSettings::kMaximumChoruses;
    inputs.settings.verseBars = 32;
    inputs.settings.chorusBars = 32;
    const auto longest = planOf(inputs);
    CHECK(longest->totalBars <= arpe::kMaxSongBars);
    CHECK(static_cast<int>(longest->sections.size()) <= arpe::kMaxSongSections);
}

TEST_CASE("plan chords cover every bar of every section", "[song][builder]")
{
    arpe::SongInputs inputs;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        inputs.settings.style = styleAt(style);
        const auto plan = planOf(inputs);
        double beats = 0.0;
        int section = 0;
        int sectionStart = 0;
        for (const auto& chord : plan->chords)
        {
            if (chord.sectionIndex != section)
            {
                sectionStart += plan->sections[static_cast<std::size_t>(section)].bars;
                section = chord.sectionIndex;
                CHECK(chord.startBar == sectionStart);
                CHECK(chord.startBeat == 0.0f);
            }
            beats += static_cast<double>(chord.lengthInBeats);
        }
        CHECK(std::abs(beats - plan->totalBars * inputs.meter.beatsPerBar()) < kTolerance);
    }
}

TEST_CASE("a written progression with sections becomes the song sections", "[song][builder]")
{
    arpe::SongInputs inputs;
    inputs.settings.source = arpe::SongSource::MyProgression;
    inputs.settings.fit = false;
    inputs.progression = "[Verse] Am F C G [Chorus] F C G Am ; Verse Chorus Verse Chorus";
    auto plan = planOf(inputs);
    CHECK(typesOf(*plan) ==
          std::vector<SectionType>{SectionType::Verse, SectionType::Chorus, SectionType::Verse, SectionType::Chorus});
    CHECK(plan->totalBars == 16);
    REQUIRE(plan->chords.size() == 16);
    CHECK(plan->chords[4].chord.root == 5);
    CHECK(plan->chords[8].chord.root == 9);

    inputs.settings.fit = true;
    inputs.settings.lengthUnit = arpe::SongLengthUnit::Bars;
    inputs.settings.barsTarget = 32;
    plan = planOf(inputs);
    CHECK(plan->totalBars == 32);
    CHECK(plan->chords[4].chord.root == plan->chords[0].chord.root);

    inputs.settings.fit = false;
    inputs.progression = "Dm7 G7 Cmaj7 Cmaj7";
    plan = planOf(inputs);
    CHECK(typesOf(*plan) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Chorus, SectionType::Outro});
    CHECK(plan->sections[0].bars == 4);
    const auto verseStart = std::find_if(plan->chords.begin(), plan->chords.end(),
                                         [](const arpe::SongChord& chord) { return chord.sectionIndex == 1; });
    const auto chorusStart = std::find_if(plan->chords.begin(), plan->chords.end(),
                                          [](const arpe::SongChord& chord) { return chord.sectionIndex == 2; });
    REQUIRE(verseStart != plan->chords.end());
    REQUIRE(chorusStart != plan->chords.end());
    CHECK(verseStart->chord.root == 2);
    CHECK(chorusStart->chord.root == 9);

    inputs.settings.choruses = 0;
    CHECK(typesOf(*planOf(inputs)) ==
          std::vector<SectionType>{SectionType::Intro, SectionType::Verse, SectionType::Outro});
}

TEST_CASE("written scale overrides are retained in the song chord plan", "[song][builder]")
{
    arpe::SongInputs inputs;
    inputs.settings.source = arpe::SongSource::MyProgression;
    inputs.settings.fit = false;
    inputs.progression = "[Verse] Dm7(dorian) G7(altered) Cmaj7(lydian) ; Verse";
    const auto plan = planOf(inputs);
    REQUIRE(plan->chords.size() == 3);
    CHECK(plan->chords[0].scale == static_cast<std::uint8_t>(arpe::ScaleType::Dorian));
    CHECK(plan->chords[1].scale == static_cast<std::uint8_t>(arpe::ScaleType::Altered));
    CHECK(plan->chords[2].scale == static_cast<std::uint8_t>(arpe::ScaleType::Lydian));
}
