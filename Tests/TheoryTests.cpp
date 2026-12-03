#include <catch2/catch_test_macros.hpp>

#include <initializer_list>
#include <string>
#include <string_view>

#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordDetector.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/Note.h"

namespace
{
arpe::Chord parseChord(std::string_view text)
{
    const auto slot = arpe::ChordParser::parseChordSlot(text);
    REQUIRE(slot.has_value());
    return slot->chord;
}

std::uint16_t maskOfNotes(std::initializer_list<int> notes)
{
    unsigned mask = 0;
    for (const int note : notes)
        mask |= 1u << arpe::pitchClassOf(note);
    return static_cast<std::uint16_t>(mask);
}

std::string requiredTonesText(std::string_view chordText)
{
    std::string text;
    for (const auto pitchClass : arpe::requiredTones(parseChord(chordText)))
        text += std::string(arpe::pitchClassName(pitchClass)) + " ";
    return text;
}
}

TEST_CASE("Dm7 holds D F A C", "[theory]")
{
    CHECK(arpe::pitchClassMask(parseChord("Dm7")) == arpe::intervalMask({2, 5, 9, 0}));
}

TEST_CASE("G7 uses G Mixolydian", "[theory]")
{
    CHECK(arpe::scaleMask(parseChord("G7")) == arpe::intervalMask({7, 9, 11, 0, 2, 4, 5}));
}

TEST_CASE("tensions and avoid notes follow the root", "[theory]")
{
    const arpe::Chord dMinorSeventh = parseChord("Dm7");
    CHECK(arpe::tensionMask(dMinorSeventh) == arpe::intervalMask({4, 7}));
    CHECK(arpe::avoidMask(dMinorSeventh) == arpe::intervalMask({11}));
}

TEST_CASE("slash chord with length parses", "[theory]")
{
    const auto slot = arpe::ChordParser::parseChordSlot("Bbm7b5/E:2");
    REQUIRE(slot.has_value());
    CHECK(slot->chord.root == 10);
    CHECK(slot->chord.quality == arpe::ChordQuality::HalfDiminished);
    CHECK(slot->chord.bass == 4);
    CHECK(slot->lengthInBeats == 2.0f);
}

TEST_CASE("chord without length lasts four beats and has its root in the bass", "[theory]")
{
    const auto slot = arpe::ChordParser::parseChordSlot("F#m7");
    REQUIRE(slot.has_value());
    CHECK(slot->chord.root == 6);
    CHECK(slot->chord.bass == 6);
    CHECK(slot->lengthInBeats == 4.0f);
}

TEST_CASE("longest quality symbol wins", "[theory]")
{
    CHECK(parseChord("C").quality == arpe::ChordQuality::Major);
    CHECK(parseChord("Cm").quality == arpe::ChordQuality::Minor);
    CHECK(parseChord("Cmaj7").quality == arpe::ChordQuality::Major7);
    CHECK(parseChord("Cmaj7#11").quality == arpe::ChordQuality::Major7Sharp11);
    CHECK(parseChord("CmMaj7").quality == arpe::ChordQuality::MinorMajor7);
    CHECK(parseChord("Cm7b5").quality == arpe::ChordQuality::HalfDiminished);
    CHECK(parseChord("C7b9").quality == arpe::ChordQuality::Dominant7Flat9);
    CHECK(parseChord("C7sus4").quality == arpe::ChordQuality::Dominant7Sus4);
    CHECK(parseChord("Cdim7").quality == arpe::ChordQuality::Diminished7);
}

TEST_CASE("progression accepts spaces and bar lines", "[theory]")
{
    const auto result = arpe::ChordParser::parseProgression("Dm7 G7 | Cmaj7:8   A7b9|");
    REQUIRE_FALSE(result.error.has_value());
    REQUIRE(result.progression.slots.size() == 4);
    CHECK(result.progression.slots[2].lengthInBeats == 8.0f);
    CHECK(arpe::ChordParser::formatProgression(result.progression) == "Dm7 G7 Cmaj7:8 A7b9");
}

TEST_CASE("parse errors report the offending token and its position", "[theory]")
{
    const auto unknownRoot = arpe::ChordParser::parseProgression("Dm7 G7 Hmaj7 C");
    REQUIRE(unknownRoot.error.has_value());
    CHECK(unknownRoot.error->token == "Hmaj7");
    CHECK(unknownRoot.error->position == 7);
    CHECK(unknownRoot.progression.slots.size() == 0);

    const auto unknownQuality = arpe::ChordParser::parseProgression("C|Cm7x");
    REQUIRE(unknownQuality.error.has_value());
    CHECK(unknownQuality.error->token == "Cm7x");
    CHECK(unknownQuality.error->position == 2);

    const auto badLength = arpe::ChordParser::parseProgression("C:0");
    REQUIRE(badLength.error.has_value());
    CHECK(badLength.error->token == "C:0");

    const auto badBass = arpe::ChordParser::parseProgression("C/X");
    REQUIRE(badBass.error.has_value());
    CHECK(badBass.error->token == "C/X");
}

TEST_CASE("progression longer than the capacity is rejected", "[theory]")
{
    std::string text;
    for (int index = 0; index <= arpe::kMaxChords; ++index)
        text += "C ";

    const auto result = arpe::ChordParser::parseProgression(text);
    REQUIRE(result.error.has_value());
    CHECK(result.error->position == static_cast<std::size_t>(2 * arpe::kMaxChords));
}

TEST_CASE("every root and quality survives parse print parse", "[theory]")
{
    for (int root = 0; root < arpe::kPitchClasses; ++root)
    {
        for (int quality = 0; quality < arpe::kChordQualityCount; ++quality)
        {
            for (const int bassOffset : {0, 5})
            {
                for (const float length : {4.0f, 2.0f, 1.5f})
                {
                    const arpe::Chord chord{static_cast<std::uint8_t>(root),
                                            static_cast<std::uint8_t>(arpe::pitchClassOf(root + bassOffset)),
                                            static_cast<arpe::ChordQuality>(quality)};
                    const arpe::ChordSlot slot{chord, length};
                    const std::string text = arpe::ChordParser::formatChordSlot(slot);
                    const auto parsed = arpe::ChordParser::parseChordSlot(text);

                    INFO(text);
                    REQUIRE(parsed.has_value());
                    CHECK(parsed->chord.root == chord.root);
                    CHECK(parsed->chord.bass == chord.bass);
                    CHECK(parsed->chord.quality == chord.quality);
                    CHECK(parsed->lengthInBeats == length);
                    CHECK(arpe::ChordParser::formatChordSlot(*parsed) == text);
                }
            }
        }
    }
}

TEST_CASE("detector finds C7 from 48 52 55 58", "[theory]")
{
    const auto chord = arpe::ChordDetector::detect(maskOfNotes({48, 52, 55, 58}), 48);
    REQUIRE(chord.has_value());
    CHECK(chord->root == 0);
    CHECK(chord->quality == arpe::ChordQuality::Dominant7);
    CHECK(chord->bass == 0);
}

TEST_CASE("detector keeps an inverted bass", "[theory]")
{
    const auto chord = arpe::ChordDetector::detect(maskOfNotes({52, 55, 60}), 52);
    REQUIRE(chord.has_value());
    CHECK(chord->root == 0);
    CHECK(chord->quality == arpe::ChordQuality::Major);
    CHECK(chord->bass == 4);
}

TEST_CASE("detector needs three distinct pitch classes", "[theory]")
{
    CHECK_FALSE(arpe::ChordDetector::detect(maskOfNotes({48, 60, 64}), 48).has_value());
}

TEST_CASE("roles depend on the chord", "[theory]")
{
    CHECK(arpe::roleOf(parseChord("Cmaj7#11"), 6) == arpe::ToneRole::Eleventh);
    CHECK(arpe::roleOf(parseChord("Cdim"), 6) == arpe::ToneRole::Fifth);
    CHECK(arpe::roleOf(parseChord("Caug"), 8) == arpe::ToneRole::Fifth);
    CHECK(arpe::roleOf(parseChord("C7alt"), 8) == arpe::ToneRole::Thirteenth);
    CHECK(arpe::roleOf(parseChord("Cdim7"), 9) == arpe::ToneRole::Seventh);
    CHECK(arpe::roleOf(parseChord("C6"), 9) == arpe::ToneRole::Sixth);
    CHECK(arpe::roleOf(parseChord("C7b9"), 3) == arpe::ToneRole::Ninth);
    CHECK(arpe::roleOf(parseChord("Cm"), 3) == arpe::ToneRole::Third);
    CHECK(arpe::roleOf(parseChord("Csus2"), 2) == arpe::ToneRole::Second);
    CHECK(arpe::roleOf(parseChord("Csus4"), 5) == arpe::ToneRole::Fourth);
    CHECK(arpe::roleOf(parseChord("C"), 2) == arpe::ToneRole::Ninth);
    CHECK(arpe::roleOf(parseChord("G7"), 5) == arpe::ToneRole::Seventh);
}

TEST_CASE("required tones follow the priority order", "[theory]")
{
    CHECK(requiredTonesText("G7") == "B F G D ");
    CHECK(requiredTonesText("C7b9") == "E Bb C Db G ");
    CHECK(requiredTonesText("Csus4") == "F C G ");
    CHECK(requiredTonesText("C6") == "E A C G ");
    CHECK(requiredTonesText("C7alt") == "E Bb C Ab ");
    CHECK(requiredTonesText("Fmaj7#11") == "A E F B C ");
}
