#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <string_view>

#include "Core/Constants.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordQuality.h"
#include "Core/Theory/Note.h"

namespace
{
using arpe::SongKey;
using arpe::SongMode;

constexpr std::array<SongMode, arpe::kSongModeCount> kModes{SongMode::Major, SongMode::Minor, SongMode::Dorian,
                                                            SongMode::Mixolydian};

SongKey keyOf(int root, SongMode mode)
{
    return SongKey{static_cast<std::uint8_t>(root), mode};
}

constexpr int kTriadTones = 3;
constexpr int kSeventhTones = 4;
constexpr std::array<int, 2> kChordSizes{kTriadTones, kSeventhTones};

bool contains(std::uint16_t mask, int pitchClass)
{
    return ((mask >> pitchClass) & 1u) != 0;
}

std::uint16_t lowestTones(const arpe::Chord& chord, int count)
{
    const auto& definition = arpe::definitionOf(chord.quality);
    unsigned mask = 0;
    for (int index = 0; index < count; ++index)
        mask |= 1u << ((chord.root + definition.tones[static_cast<std::size_t>(index)]) % arpe::kPitchClasses);
    return static_cast<std::uint16_t>(mask);
}
}

TEST_CASE("song types have the listed sizes and constants", "[song][types]")
{
    STATIC_REQUIRE(arpe::kSectionTypeCount == 8);
    STATIC_REQUIRE(static_cast<int>(arpe::SectionType::Outro) == arpe::kSectionTypeCount - 1);
    STATIC_REQUIRE(arpe::kSongModeCount == 4);
    STATIC_REQUIRE(static_cast<int>(SongMode::Mixolydian) == arpe::kSongModeCount - 1);
    STATIC_REQUIRE(static_cast<int>(arpe::TransitionKind::Cadence) == 7);
    STATIC_REQUIRE(arpe::kMaxSongSections == 64);
    STATIC_REQUIRE(arpe::kMaxSongBars == 4096);
    CHECK(keyOf(2, SongMode::Dorian) == keyOf(2, SongMode::Dorian));
    CHECK_FALSE(keyOf(2, SongMode::Dorian) == keyOf(2, SongMode::Minor));
    CHECK_FALSE(keyOf(2, SongMode::Dorian) == keyOf(3, SongMode::Dorian));
}

TEST_CASE("the twelve root names round trip", "[song][types]")
{
    constexpr std::array<std::string_view, arpe::kPitchClasses> kNames{"C",  "C#", "D",  "D#", "E",  "F",
                                                                       "F#", "G",  "G#", "A",  "A#", "B"};
    for (int root = 0; root < arpe::kPitchClasses; ++root)
    {
        INFO("root " << root);
        CHECK(arpe::songRootName(root) == kNames[static_cast<std::size_t>(root)]);
        CHECK(arpe::songRootFromName(arpe::songRootName(root)) == root);
    }
}

TEST_CASE("root names accept sharps and flats", "[song][types]")
{
    CHECK(arpe::songRootFromName("Bb") == 10);
    CHECK(arpe::songRootFromName("Gb") == 6);
    CHECK(arpe::songRootFromName("E#") == 5);
    CHECK(arpe::songRootFromName("Cb") == 11);
    CHECK_FALSE(arpe::songRootFromName("").has_value());
    CHECK_FALSE(arpe::songRootFromName("H").has_value());
    CHECK_FALSE(arpe::songRootFromName("Cx").has_value());
    CHECK_FALSE(arpe::songRootFromName("C#b").has_value());
}

TEST_CASE("natural notes map to their pitch classes in the order A to G", "[song][types]")
{
    constexpr std::array<std::string_view, arpe::kNaturalRootCount> kLetters{"A", "B", "C", "D", "E", "F", "G"};
    constexpr std::array<int, arpe::kNaturalRootCount> kPitchClasses{9, 11, 0, 2, 4, 5, 7};
    const auto naturals = arpe::naturalRoots();
    for (std::size_t index = 0; index < naturals.size(); ++index)
    {
        CHECK(naturals[index].name == kLetters[index]);
        CHECK(naturals[index].pitchClass == kPitchClasses[index]);
        CHECK(arpe::songRootFromName(naturals[index].name) == kPitchClasses[index]);
    }
}

TEST_CASE("the key scale is the mode transposed to the root", "[song][types]")
{
    CHECK(arpe::songKeyScaleMask(keyOf(0, SongMode::Major)) == arpe::intervalMask({0, 2, 4, 5, 7, 9, 11}));
    CHECK(arpe::songKeyScaleMask(keyOf(9, SongMode::Minor)) == arpe::intervalMask({0, 2, 4, 5, 7, 9, 11}));
    CHECK(arpe::songKeyScaleMask(keyOf(2, SongMode::Dorian)) == arpe::intervalMask({0, 2, 4, 5, 7, 9, 11}));
    CHECK(arpe::songKeyScaleMask(keyOf(7, SongMode::Mixolydian)) == arpe::intervalMask({0, 2, 4, 5, 7, 9, 11}));
    CHECK(arpe::songKeyScaleMask(keyOf(0, SongMode::Minor)) == arpe::intervalMask({0, 2, 3, 5, 7, 8, 10}));
}

TEST_CASE("C major gives the seven diatonic seventh chords", "[song][types]")
{
    using arpe::ChordQuality;
    const auto chords = arpe::diatonicChords(keyOf(0, SongMode::Major));
    constexpr std::array<int, arpe::kDiatonicDegreeCount> kRoots{0, 2, 4, 5, 7, 9, 11};
    constexpr std::array<ChordQuality, arpe::kDiatonicDegreeCount> kQualities{
        ChordQuality::Major7,    ChordQuality::Minor7, ChordQuality::Minor7,        ChordQuality::Major7,
        ChordQuality::Dominant7, ChordQuality::Minor7, ChordQuality::HalfDiminished};
    for (std::size_t degree = 0; degree < chords.size(); ++degree)
    {
        CHECK(chords[degree].root == kRoots[degree]);
        CHECK(chords[degree].bass == kRoots[degree]);
        CHECK(chords[degree].quality == kQualities[degree]);
    }
}

TEST_CASE("diatonic chords use the pitch classes of the mode scale from the root", "[song][types]")
{
    int cases = 0;
    for (int root = 0; root < arpe::kPitchClasses; ++root)
        for (const auto mode : kModes)
        {
            const auto key = keyOf(root, mode);
            INFO("root " << root << " mode " << static_cast<int>(mode));
            const auto scale = arpe::songKeyScaleMask(key);
            const auto chords = arpe::diatonicChords(key);
            CHECK(chords[0].root == root);
            std::uint16_t roots = 0;
            for (const auto& chord : chords)
            {
                CHECK(contains(scale, chord.root));
                CHECK(arpe::definitionOf(chord.quality).toneCount == kSeventhTones);
                roots = static_cast<std::uint16_t>(roots | (1u << chord.root));
            }
            CHECK(roots == scale);
            for (const int size : kChordSizes)
            {
                for (const auto& chord : chords)
                    CHECK((lowestTones(chord, size) & ~scale) == 0);
                ++cases;
            }
        }
    CHECK(cases == arpe::kPitchClasses * arpe::kSongModeCount * static_cast<int>(kChordSizes.size()));
}

TEST_CASE("transposing a key moves every diatonic chord root by the same interval", "[song][types]")
{
    for (int root = 0; root < arpe::kPitchClasses; ++root)
        for (const auto mode : kModes)
            for (int shift = 0; shift < arpe::kPitchClasses; ++shift)
            {
                const auto original = arpe::diatonicChords(keyOf(root, mode));
                const auto moved = arpe::diatonicChords(keyOf((root + shift) % arpe::kPitchClasses, mode));
                for (std::size_t degree = 0; degree < original.size(); ++degree)
                {
                    CHECK(moved[degree].root == (original[degree].root + shift) % arpe::kPitchClasses);
                    CHECK(moved[degree].quality == original[degree].quality);
                }
            }
}
