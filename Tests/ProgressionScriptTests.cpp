#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "Core/Theory/ChordParser.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/ProgressionScript.h"

namespace
{
using arpe::ChordParser;
using arpe::ProgressionScript;

std::string canonical(const std::string& text)
{
    const auto parsed = ProgressionScript::parse(text);
    INFO(text);
    REQUIRE_FALSE(parsed.error.has_value());
    return ProgressionScript::format(parsed.source);
}

std::string expanded(const std::string& text)
{
    const auto result = ChordParser::parseProgression(text);
    INFO(text);
    REQUIRE_FALSE(result.error.has_value());
    return ChordParser::formatProgression(result.progression);
}

void requireError(const std::string& text, const std::string& token, std::size_t position)
{
    const auto result = ChordParser::parseProgression(text);
    INFO(text);
    REQUIRE(result.error.has_value());
    CHECK(result.error->token == token);
    CHECK(result.error->position == position);
}
}

TEST_CASE("sections play in order without a form and follow the form otherwise", "[theory][script]")
{
    CHECK(expanded("[A] Dm7 G7 Cmaj7:8 [B] Em7 A7 Dm7 G7") == "Dm7 G7 Cmaj7:8 Em7 A7 Dm7 G7");
    CHECK(expanded("[A] Dm7 G7 [B] Em7 A7 ; A A B A") == "Dm7 G7 Dm7 G7 Em7 A7 Dm7 G7");
    CHECK(canonical("[A]  Dm7 G7 |[B] Em7 A7;A A B A") == "[A] Dm7 G7 [B] Em7 A7 ; A A B A");
}

TEST_CASE("repeats cover the chords since the section start or the previous repeat", "[theory][script]")
{
    CHECK(expanded("Dm7 G7 x2") == "Dm7 G7 Dm7 G7");
    CHECK(expanded("C x2 Dm7 G7 x3") == "C C Dm7 G7 Dm7 G7 Dm7 G7");
    CHECK(expanded("[A] C x2 [B] F x2 ; B A") == "F F C C");
    CHECK(canonical("Dm7 G7 x2 C x1") == "Dm7 G7 x2 C");
}

TEST_CASE("keys and Roman numerals cover prefixes and the eighteen qualities", "[theory][script]")
{
    CHECK(expanded("key=Bb ii7 V7 Imaj7 vi7") == "Cm7 F7 Bbmaj7 Gm7");
    CHECK(expanded("key=C bVII7 #IVm7b5 bIIImaj7 viidim7 iv6 imaj7") == "Bb7 F#m7b5 Ebmaj7 Bdim7 Fm6 CmMaj7");
    CHECK(expanded("key=Am i7 iv7 V7alt") == "Am7 Dm7 E7alt");

    for (int root = 0; root < arpe::kPitchClasses; ++root)
    {
        for (int quality = 0; quality < arpe::kChordQualityCount; ++quality)
        {
            for (const int degree : {0, 1, 6, 10})
            {
                const auto chordRoot = static_cast<std::uint8_t>(arpe::pitchClassOf(root + degree));
                const arpe::ChordSlot slot{
                    arpe::Chord{chordRoot, chordRoot, static_cast<arpe::ChordQuality>(quality)}, 2.0f};
                const arpe::Key key{static_cast<std::uint8_t>(root), false};
                const std::string text =
                    ProgressionScript::formatKey(key) + " " + ProgressionScript::formatNumeral(slot, key);
                INFO(text);
                CHECK(canonical(text) == text);
                const auto result = ChordParser::parseProgression(text);
                REQUIRE(result.progression.slots.size() == 1);
                CHECK(result.progression.slots[0].chord == slot.chord);
                CHECK(result.progression.slots[0].lengthInBeats == 2.0f);
            }
        }
    }
}

TEST_CASE("scale overrides reach the chord scale selector", "[theory][script]")
{
    const auto result = ChordParser::parseProgression("Dm7(dorian) G7(ALTERED):2 Cmaj7/E(lydian):8");
    REQUIRE_FALSE(result.error.has_value());
    const auto& slots = result.progression.slots;
    CHECK(slots[0].scale == static_cast<std::uint8_t>(arpe::ScaleType::Dorian));
    CHECK(slots[1].scale == static_cast<std::uint8_t>(arpe::ScaleType::Altered));
    CHECK(slots[1].lengthInBeats == 2.0f);
    CHECK(slots[2].chord.bass == 4);
    CHECK(ChordParser::formatProgression(result.progression) == "Dm7(dorian) G7(altered):2 Cmaj7/E(lydian):8");

    const arpe::ChordScale chosen = arpe::ChordScaleSelector::select(slots[1], {}, arpe::Key{}, nullptr);
    CHECK(chosen.scale == arpe::ScaleType::Altered);
    CHECK(chosen.mask == arpe::transposeMask(arpe::scaleIntervalMask(arpe::ScaleType::Altered), 7));

    for (int scale = 0; scale < arpe::kScaleTypeCount; ++scale)
    {
        const std::string text = "C(" + std::string(arpe::scaleName(static_cast<arpe::ScaleType>(scale))) + ")";
        CHECK(canonical(text) == text);
    }
}

TEST_CASE("the script round trips sections, forms, repeats, keys, numerals and overrides", "[theory][script]")
{
    for (const std::string text :
         {"[A] Dm7 G7 Cmaj7:8 [B] Em7 A7 Dm7 G7 ; A A B A", "Dm7 G7 x2 Cmaj7:8",
          "key=Bb ii7 V7 Imaj7 vi7", "[Intro] key=Ebm i7 x4 [Head] key=Eb ii7(dorian):2 V7alt:2 Imaj7:8 ; Intro Head Head",
          "Dm7(dorian) G7(altered) key=F Imaj7 Gm7 bVII7(lydianDominant):2"})
    {
        CHECK(canonical(text) == text);
        CHECK(canonical(canonical(text)) == canonical(text));
    }
}

TEST_CASE("script errors point at the offending token", "[theory][script]")
{
    requireError("Dm7 ii7", "ii7", 4);
    requireError("[A] C [A] F", "[A]", 6);
    requireError("[A] C ; A Z", "Z", 10);
    requireError("C [A] F ; A", ";", 8);
    requireError("x2 C", "x2", 0);
    requireError("C x17", "x17", 2);
    requireError("C x0", "x0", 2);
    requireError("key=H C", "key=H", 0);
    requireError("C(mystery)", "C(mystery)", 0);
    requireError("[] C", "[]", 0);
}

TEST_CASE("expansion beyond 256 chords is rejected", "[theory][script]")
{
    CHECK(arpe::kMaxChords == 256);
    std::string text;
    for (int index = 0; index < 16; ++index)
        text += "C ";
    text += "x16";
    const auto full = ChordParser::parseProgression(text);
    REQUIRE_FALSE(full.error.has_value());
    CHECK(full.progression.slots.size() == 256);

    const auto overflow = ChordParser::parseProgression(text + " A");
    REQUIRE(overflow.error.has_value());
    CHECK(overflow.error->token == "A");
}

TEST_CASE("transposing by twelve semitones returns the original text", "[theory][script]")
{
    for (const std::string text :
         {"[A] Dm7 G7 Cmaj7:8 [B] F#m7b5 B7b9 Em7 x2 ; A A B A", "key=Bb ii7 V7 Imaj7 vi7",
          "Dm7(dorian) G7/B(altered):2 key=Ebm i7 bVImaj7"})
    {
        const auto parsed = ProgressionScript::parse(text);
        REQUIRE_FALSE(parsed.error.has_value());
        auto source = parsed.source;
        for (int step = 0; step < 12; ++step)
            source = ProgressionScript::transposed(source, 1);
        CHECK(ProgressionScript::format(source) == text);
        CHECK(ProgressionScript::format(ProgressionScript::transposed(parsed.source, -12)) == text);
        CHECK(ProgressionScript::format(ProgressionScript::transposed(parsed.source, 2)) != text);
    }
    const auto up = ProgressionScript::transposed(ProgressionScript::parse("key=C ii7 V7 Dm7").source, 2);
    CHECK(ProgressionScript::format(up) == "key=D ii7 V7 Em7");
}

TEST_CASE("Roman display and the diatonic palette follow the analysed key", "[theory][script]")
{
    const auto parsed = ProgressionScript::parse("Cm7 F7 Bbmaj7 Gm7");
    REQUIRE_FALSE(parsed.error.has_value());
    const arpe::Key key = ProgressionScript::analysedKey(parsed.source);
    CHECK(key == arpe::Key{10, false});

    const auto roman = ProgressionScript::withNumerals(parsed.source, key);
    CHECK(ProgressionScript::usesNumerals(roman));
    CHECK(ProgressionScript::format(roman) == "key=Bb ii7 V7 Imaj7 vi7");
    const auto names = ProgressionScript::withNumerals(roman, std::nullopt);
    CHECK_FALSE(ProgressionScript::usesNumerals(names));
    CHECK(expanded(ProgressionScript::format(names)) == "Cm7 F7 Bbmaj7 Gm7");

    std::vector<std::string> palette;
    for (const auto& slot : ProgressionScript::diatonicChords(key))
        palette.push_back(ChordParser::formatChordSlot(slot));
    CHECK(palette == std::vector<std::string>{"Bbmaj7", "Cm7", "Dm7", "Ebmaj7", "F7", "Gm7", "Am7b5"});

    std::vector<std::string> minor;
    for (const auto& slot : ProgressionScript::diatonicChords(arpe::Key{9, true}))
        minor.push_back(ChordParser::formatChordSlot(slot));
    CHECK(minor == std::vector<std::string>{"Am7", "Bm7b5", "Cmaj7", "Dm7", "E7", "Fmaj7", "G7"});
}
