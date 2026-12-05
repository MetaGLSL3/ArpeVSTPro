#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Core/Song/SongTemplates.h"
#include "Core/Theory/ProgressionScript.h"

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
