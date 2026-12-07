#include <catch2/catch_test_macros.hpp>

#include <array>
#include <set>
#include <string>
#include <vector>

#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Note.h"
#include "Core/Theory/Scale.h"

namespace
{
using arpe::NoteClass;
using arpe::ScaleType;

constexpr int kC = 0;
constexpr int kEb = 3;
constexpr int kG = 7;
constexpr int kBb = 10;
constexpr int kB = 11;

struct Analyzed
{
    arpe::Progression progression;
    arpe::HarmonicAnalysis analysis;

    const arpe::Chord& chord(std::size_t index) const { return progression.slots[index].chord; }

    arpe::ChordScale scale(std::size_t index) const
    {
        const auto& function = analysis.functions[index];
        const arpe::Chord* target = function.resolvesTo >= 0 ? &chord(static_cast<std::size_t>(function.resolvesTo))
                                                              : nullptr;
        return arpe::ChordScaleSelector::select(chord(index), function, analysis.keys[index], target);
    }
};

Analyzed analyze(const std::string& text)
{
    const auto parsed = arpe::ChordParser::parseProgression(text);
    REQUIRE_FALSE(parsed.error.has_value());
    return {parsed.progression, arpe::KeyAnalyzer::analyze(parsed.progression)};
}

arpe::Chord chordOf(const std::string& symbol)
{
    return analyze(symbol).chord(0);
}

bool isKey(const arpe::Key& key, int root, bool minor)
{
    return key.root == root && key.minor == minor;
}

arpe::PitchClassClasses classesOf(const std::string& symbol, arpe::Key key, const std::string& next = {})
{
    const auto chord = chordOf(symbol);
    const auto target = next.empty() ? std::vector<arpe::Chord>{} : std::vector<arpe::Chord>{chordOf(next)};
    const arpe::Chord* nextChord = target.empty() ? nullptr : &target[0];
    const auto function = arpe::ChordFunctionAnalyzer::describe(chord, key, nextChord, false);
    return arpe::ChordScaleSelector::classify(chord, arpe::ChordScaleSelector::select(chord, function, key, nextChord));
}
}

TEST_CASE("scale library masks", "[theory][scale]")
{
    using arpe::intervalMask;
    const std::array<std::pair<ScaleType, std::uint16_t>, 24> expected{{
        {ScaleType::Ionian, intervalMask({0, 2, 4, 5, 7, 9, 11})},
        {ScaleType::Dorian, intervalMask({0, 2, 3, 5, 7, 9, 10})},
        {ScaleType::Mixolydian, intervalMask({0, 2, 4, 5, 7, 9, 10})},
        {ScaleType::Lydian, intervalMask({0, 2, 4, 6, 7, 9, 11})},
        {ScaleType::Aeolian, intervalMask({0, 2, 3, 5, 7, 8, 10})},
        {ScaleType::MelodicMinor, intervalMask({0, 2, 3, 5, 7, 9, 11})},
        {ScaleType::LocrianNatural2, intervalMask({0, 2, 3, 5, 6, 8, 10})},
        {ScaleType::Altered, intervalMask({0, 1, 3, 4, 6, 8, 10})},
        {ScaleType::WholeTone, intervalMask({0, 2, 4, 6, 8, 10})},
        {ScaleType::WholeHalf, intervalMask({0, 2, 3, 5, 6, 8, 9, 11})},
        {ScaleType::HalfWhole, intervalMask({0, 1, 3, 4, 6, 7, 9, 10})},
        {ScaleType::Phrygian, intervalMask({0, 1, 3, 5, 7, 8, 10})},
        {ScaleType::Locrian, intervalMask({0, 1, 3, 5, 6, 8, 10})},
        {ScaleType::HarmonicMinor, intervalMask({0, 2, 3, 5, 7, 8, 11})},
        {ScaleType::PhrygianDominant, intervalMask({0, 1, 4, 5, 7, 8, 10})},
        {ScaleType::LydianDominant, intervalMask({0, 2, 4, 6, 7, 9, 10})},
        {ScaleType::LydianAugmented, intervalMask({0, 2, 4, 6, 8, 9, 11})},
        {ScaleType::MajorPentatonic, intervalMask({0, 2, 4, 7, 9})},
        {ScaleType::MinorPentatonic, intervalMask({0, 3, 5, 7, 10})},
        {ScaleType::Blues, intervalMask({0, 3, 5, 6, 7, 10})},
        {ScaleType::MajorBlues, intervalMask({0, 2, 3, 4, 7, 9})},
        {ScaleType::BebopDominant, intervalMask({0, 2, 4, 5, 7, 9, 10, 11})},
        {ScaleType::BebopMajor, intervalMask({0, 2, 4, 5, 7, 8, 9, 11})},
        {ScaleType::BebopDorian, intervalMask({0, 2, 3, 4, 5, 7, 9, 10})},
    }};
    REQUIRE(expected.size() == static_cast<std::size_t>(arpe::kScaleTypeCount));
    for (const auto& [scale, mask] : expected)
    {
        INFO("scale " << static_cast<int>(scale));
        CHECK(arpe::scaleIntervalMask(scale) == mask);
    }
}

TEST_CASE("ii V I is analysed in C major with Dorian, Mixolydian and Ionian", "[theory][harmony]")
{
    const auto analyzed = analyze("Dm7 G7 Cmaj7");
    for (std::size_t index = 0; index < 3; ++index)
        CHECK(isKey(analyzed.analysis.keys[index], kC, false));

    CHECK(analyzed.scale(0).scale == ScaleType::Dorian);
    CHECK(analyzed.scale(1).scale == ScaleType::Mixolydian);
    CHECK(analyzed.scale(2).scale == ScaleType::Ionian);
    CHECK(analyzed.analysis.functions[0].degree == 2);
    CHECK(analyzed.analysis.functions[1].degree == 5);
    CHECK(analyzed.analysis.functions[1].resolvesTo == 2);
    CHECK_FALSE(analyzed.analysis.functions[1].secondaryDominant);
}

TEST_CASE("a major to minor modulation keeps each half in its key", "[theory][harmony]")
{
    const auto analyzed = analyze("Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8");
    for (std::size_t index = 0; index < 4; ++index)
    {
        INFO("chord " << index << " key " << int(analyzed.analysis.keys[index].root) << " minor " << analyzed.analysis.keys[index].minor);
        CHECK(isKey(analyzed.analysis.keys[index], kBb, false));
    }
    for (std::size_t index = 4; index < 7; ++index)
        CHECK(isKey(analyzed.analysis.keys[index], kG, true));

    CHECK(analyzed.scale(4).scale == ScaleType::LocrianNatural2);
    CHECK(analyzed.scale(5).scale == ScaleType::Altered);
    CHECK(analyzed.scale(0).scale == ScaleType::Dorian);
    CHECK(analyzed.scale(1).scale == ScaleType::Mixolydian);
    CHECK(analyzed.scale(3).scale == ScaleType::Lydian);
    CHECK(analyzed.scale(6).scale == ScaleType::Dorian);
}

TEST_CASE("a twelve bar blues is made of blues dominants", "[theory][harmony]")
{
    const auto analyzed = analyze("C7 F7 C7 C7 F7 F7 C7 C7 G7 F7 C7 G7");
    CHECK(analyzed.analysis.bluesLike);
    for (std::size_t index = 0; index < 12; ++index)
    {
        INFO("chord " << index);
        CHECK(analyzed.analysis.functions[index].bluesDominant);
        const auto scale = analyzed.scale(index);
        CHECK(scale.blueNotes);
        CHECK(scale.scale == ScaleType::Mixolydian);
    }
    CHECK(arpe::ChordScaleSelector::classOf(arpe::ChordScaleSelector::classify(
                                                 analyzed.chord(0), analyzed.scale(0)),
                                             kEb) == NoteClass::Blue);
}

TEST_CASE("the three tonic cycle finds B, G and Eb", "[theory][harmony]")
{
    const auto analyzed = analyze("Bmaj7:2 D7:2 Gmaj7:2 Bb7:2 Ebmaj7 Am7:2 D7:2 Gmaj7:2 Bb7:2 Ebmaj7:2 F#7:2 Bmaj7 "
                                  "Fm7:2 Bb7:2 Ebmaj7 Am7:2 D7:2 Gmaj7 C#m7:2 F#7:2 Bmaj7 Fm7:2 Bb7:2 Ebmaj7 "
                                  "C#m7:2 F#7:2");
    std::set<int> tonics;
    for (std::size_t index = 0; index < analyzed.progression.slots.size(); ++index)
        if (!analyzed.analysis.keys[index].minor)
            tonics.insert(analyzed.analysis.keys[index].root);

    CHECK(tonics.count(kB) == 1);
    CHECK(tonics.count(kG) == 1);
    CHECK(tonics.count(kEb) == 1);
}

TEST_CASE("Am F C G accepts A minor or C major and picks the matching scales", "[theory][harmony]")
{
    const auto analyzed = analyze("Am F C G");
    const auto key = analyzed.analysis.keys[0];
    CHECK((isKey(key, kC, false) || isKey(key, 9, true)));

    CHECK(analyzed.scale(0).scale == ScaleType::Aeolian);
    CHECK(analyzed.scale(1).scale == ScaleType::Lydian);
    CHECK(analyzed.scale(2).scale == ScaleType::Ionian);
    CHECK(analyzed.scale(3).scale == ScaleType::Mixolydian);
}

TEST_CASE("secondary, tritone and backdoor dominants are flagged", "[theory][harmony]")
{
    const auto secondary = analyze("Dm7 G7 Cmaj7 A7 Dm7 G7 Cmaj7");
    CHECK(secondary.analysis.functions[3].secondaryDominant);
    CHECK(secondary.analysis.functions[3].resolvesTo == 4);
    CHECK_FALSE(secondary.analysis.functions[1].secondaryDominant);

    const auto tritone = analyze("Dm7 Db7 Cmaj7 Dm7 Db7 Cmaj7");
    CHECK(tritone.analysis.functions[1].tritoneSubstitute);
    CHECK(tritone.scale(1).scale == ScaleType::LydianDominant);

    const auto backdoor = analyze("Cmaj7 Dm7 G7 Cmaj7 Fm7 Bb7 Cmaj7 Cmaj7");
    CHECK(backdoor.analysis.functions[5].backdoorDominant);
    CHECK(backdoor.scale(5).scale == ScaleType::LydianDominant);

    const auto minorTarget = analyze("Am7b5 D7b9 Gm7 Am7b5 D7b9 Gm7");
    CHECK(minorTarget.scale(1).scale == ScaleType::PhrygianDominant);
}

TEST_CASE("the next chord is predicted from the key and the function", "[theory][harmony]")
{
    const arpe::Key cMajor{kC, false};
    const arpe::Key cMinor{kC, true};

    const auto afterFive = arpe::ChordFunctionAnalyzer::predictNext(chordOf("G7"), cMajor);
    REQUIRE(afterFive.has_value());
    CHECK(afterFive->root == kC);
    CHECK(afterFive->quality == arpe::ChordQuality::Major7);

    const auto afterMinorFive = arpe::ChordFunctionAnalyzer::predictNext(chordOf("G7b9"), cMinor);
    REQUIRE(afterMinorFive.has_value());
    CHECK(afterMinorFive->quality == arpe::ChordQuality::Minor7);

    const auto afterTwo = arpe::ChordFunctionAnalyzer::predictNext(chordOf("Dm7"), cMajor);
    REQUIRE(afterTwo.has_value());
    CHECK(afterTwo->root == kG);
    CHECK(afterTwo->quality == arpe::ChordQuality::Dominant7);

    const auto afterSecondary = arpe::ChordFunctionAnalyzer::predictNext(chordOf("A7"), cMajor);
    REQUIRE(afterSecondary.has_value());
    CHECK(afterSecondary->root == 2);
    CHECK(afterSecondary->quality == arpe::ChordQuality::Minor7);

    CHECK_FALSE(arpe::ChordFunctionAnalyzer::predictNext(chordOf("Cmaj7"), cMajor).has_value());
    CHECK_FALSE(arpe::ChordFunctionAnalyzer::predictNext(chordOf("Fmaj7"), cMajor).has_value());
}

TEST_CASE("the live key follows the last chords", "[theory][harmony]")
{
    arpe::LiveKeyTracker tracker;
    CHECK_FALSE(tracker.hasKey());
    for (const char* symbol : {"Dm7", "G7", "Cmaj7"})
        tracker.push(chordOf(symbol));
    CHECK(isKey(tracker.key(), kC, false));

    for (int repeat = 0; repeat < 3; ++repeat)
        for (const char* symbol : {"Em7", "A7", "Dmaj7"})
            tracker.push(chordOf(symbol));
    CHECK(tracker.chordCount() == arpe::KeyAnalyzer::kLiveWindow);
    CHECK(isKey(tracker.key(), 2, false));
}

TEST_CASE("note classification of Cmaj7 in C", "[theory][scale]")
{
    const auto classes = classesOf("Cmaj7", {kC, false});
    const std::array<NoteClass, 12> expected{
        NoteClass::ChordTone, NoteClass::Chromatic, NoteClass::Tension,   NoteClass::Chromatic,
        NoteClass::GuideTone, NoteClass::Avoid,     NoteClass::Chromatic, NoteClass::ChordTone,
        NoteClass::Chromatic, NoteClass::Tension,   NoteClass::Chromatic, NoteClass::GuideTone};
    CHECK(classes == expected);
}

TEST_CASE("note classification of G7 in C", "[theory][scale]")
{
    const auto classes = classesOf("G7", {kC, false}, "Cmaj7");
    const std::array<NoteClass, 12> expected{
        NoteClass::Tension,   NoteClass::Chromatic, NoteClass::ChordTone, NoteClass::Chromatic,
        NoteClass::Tension,   NoteClass::GuideTone, NoteClass::Chromatic, NoteClass::ChordTone,
        NoteClass::Chromatic, NoteClass::Tension,   NoteClass::Chromatic, NoteClass::GuideTone};
    CHECK(classes == expected);
}

TEST_CASE("note classification of G7b9 in C minor", "[theory][scale]")
{
    const auto classes = classesOf("G7b9", {kC, true}, "Cm7");
    const std::array<NoteClass, 12> expected{
        NoteClass::Tension,   NoteClass::Chromatic, NoteClass::ChordTone, NoteClass::Tension,
        NoteClass::Chromatic, NoteClass::GuideTone, NoteClass::Chromatic, NoteClass::ChordTone,
        NoteClass::ChordTone, NoteClass::Chromatic, NoteClass::Chromatic, NoteClass::GuideTone};
    CHECK(classes == expected);
}

TEST_CASE("note classification of Dm7b5 in C minor", "[theory][scale]")
{
    const auto classes = classesOf("Dm7b5", {kC, true});
    const std::array<NoteClass, 12> expected{
        NoteClass::GuideTone, NoteClass::Chromatic, NoteClass::ChordTone, NoteClass::Chromatic,
        NoteClass::Tension,   NoteClass::GuideTone, NoteClass::Chromatic, NoteClass::Tension,
        NoteClass::ChordTone, NoteClass::Chromatic, NoteClass::Tension,   NoteClass::Chromatic};
    CHECK(classes == expected);
}

TEST_CASE("harmonic analysis ships with the progression", "[theory][harmony]")
{
    const auto analyzed = analyze("Dm7 G7 Cmaj7 A7b9");
    CHECK(analyzed.analysis.chordCount == 4);
    CHECK(isKey(analyzed.analysis.keys[0], kC, false));
}

TEST_CASE("ambiguous key analysis exposes confidence and falls back to chord tones", "[theory][harmony]")
{
    const auto ambiguous = analyze("Cmaj7");
    const auto scale = arpe::ChordScaleSelector::select(
        ambiguous.chord(0), ambiguous.analysis.functions[0], ambiguous.analysis.keys[0], nullptr,
        ambiguous.analysis.keyConfidence[0]);
    CHECK(ambiguous.analysis.keyConfidence[0] < arpe::ChordScaleSelector::kMinimumKeyConfidence);
    CHECK(scale.selectionSource == arpe::ChordScale::SelectionSource::ChordToneFallback);
    CHECK(scale.confidence == ambiguous.analysis.keyConfidence[0]);
    CHECK(scale.mask == arpe::pitchClassMask(ambiguous.chord(0)));

    const auto resolved = analyze("Dm7 G7 Cmaj7");
    for (std::size_t index = 0; index < resolved.progression.slots.size(); ++index)
        CHECK(resolved.analysis.keyConfidence[index] >= arpe::ChordScaleSelector::kMinimumKeyConfidence);
}

TEST_CASE("every chord root quality and scale override preserves chord tones", "[theory][harmony]")
{
    std::array<bool, arpe::kScaleTypeCount> acceptedOverrides{};
    for (int root = 0; root < arpe::kPitchClasses; ++root)
    {
        for (int quality = 0; quality < arpe::kChordQualityCount; ++quality)
        {
            const arpe::Chord chord{static_cast<std::uint8_t>(root), static_cast<std::uint8_t>(root),
                                    static_cast<arpe::ChordQuality>(quality)};
            const auto inferred = arpe::ChordScaleSelector::select(chord, {}, {static_cast<std::uint8_t>(root), false},
                                                                    nullptr);
            INFO("root " << root << " quality " << quality);
            CHECK((inferred.mask & arpe::pitchClassMask(chord)) == arpe::pitchClassMask(chord));

            for (int scaleIndex = 0; scaleIndex < arpe::kScaleTypeCount; ++scaleIndex)
            {
                const auto scale = static_cast<ScaleType>(scaleIndex);
                const arpe::ChordSlot slot{chord, 4.0f, static_cast<std::uint8_t>(scaleIndex)};
                const auto selected = arpe::ChordScaleSelector::select(
                    slot, {}, {static_cast<std::uint8_t>(root), false}, nullptr, 0);
                if (selected.selectionSource == arpe::ChordScale::SelectionSource::ExplicitOverride)
                {
                    acceptedOverrides[static_cast<std::size_t>(scaleIndex)] = true;
                    CHECK(selected.scale == scale);
                    CHECK(selected.mask == arpe::transposeMask(arpe::scaleIntervalMask(scale), chord.root));
                    const std::uint16_t essentialTones = static_cast<std::uint16_t>(
                        (1u << root) | arpe::ChordScaleSelector::guideToneMask(chord));
                    CHECK((selected.mask & essentialTones) == essentialTones);
                }
                else
                {
                    CHECK(selected.selectionSource == arpe::ChordScale::SelectionSource::ChordToneFallback);
                    CHECK(selected.overrideRejected);
                    CHECK(selected.mask == arpe::pitchClassMask(chord));
                }
                CHECK((selected.mask & (1u << root)) != 0);
            }
        }
    }

    for (int scaleIndex = 0; scaleIndex < arpe::kScaleTypeCount; ++scaleIndex)
    {
        INFO("scale " << scaleIndex);
        CHECK(acceptedOverrides[static_cast<std::size_t>(scaleIndex)]);
    }
}

TEST_CASE("explicit compatible scales win and incompatible scales use a visible fallback", "[theory][harmony]")
{
    const auto cMajorSeventh = chordOf("Cmaj7");
    const auto compatible = arpe::ChordSlot{cMajorSeventh, 4.0f, static_cast<std::uint8_t>(ScaleType::Lydian)};
    const auto selected =
        arpe::ChordScaleSelector::select(compatible, {}, {kC, false}, nullptr, 0);
    CHECK(selected.selectionSource == arpe::ChordScale::SelectionSource::ExplicitOverride);
    CHECK(selected.scale == ScaleType::Lydian);
    CHECK(selected.confidence == 100);
    CHECK_FALSE(selected.overrideRejected);

    const auto incompatible = arpe::ChordSlot{cMajorSeventh, 4.0f, static_cast<std::uint8_t>(ScaleType::Dorian)};
    const auto fallback =
        arpe::ChordScaleSelector::select(incompatible, {}, {kC, false}, nullptr, 100);
    CHECK(fallback.selectionSource == arpe::ChordScale::SelectionSource::ChordToneFallback);
    CHECK(fallback.overrideRejected);
    CHECK(fallback.mask == arpe::pitchClassMask(cMajorSeventh));

    const auto diminished = arpe::ChordScaleSelector::select(chordOf("Cdim7"), {}, {kC, false}, nullptr);
    CHECK(diminished.scale == ScaleType::WholeHalf);
    const auto altered = arpe::ChordScaleSelector::select(chordOf("C7alt"), {}, {kC, false}, nullptr);
    CHECK(altered.scale == ScaleType::Altered);
    const auto lowConfidenceDiminished =
        arpe::ChordScaleSelector::select(chordOf("Cdim7"), {}, {kC, false}, nullptr, 0);
    CHECK(lowConfidenceDiminished.scale == ScaleType::WholeHalf);
    CHECK(lowConfidenceDiminished.selectionSource == arpe::ChordScale::SelectionSource::HarmonicContext);
}

TEST_CASE("borrowed chords and enharmonic roots retain their harmonic identity", "[theory][harmony]")
{
    const auto borrowedChord = chordOf("Fm7");
    const auto next = chordOf("Bb7");
    const auto borrowedFunction =
        arpe::ChordFunctionAnalyzer::describe(borrowedChord, {kC, false}, &next, false);
    const auto borrowedScale =
        arpe::ChordScaleSelector::select(borrowedChord, borrowedFunction, {kC, false}, &next);
    CHECK(borrowedScale.scale == ScaleType::Dorian);

    CHECK(chordOf("C#7") == chordOf("Db7"));
    const auto slashChord = chordOf("Cmaj7/D");
    CHECK(slashChord.root == kC);
    CHECK(slashChord.bass == 2);

    const auto invalidOverride =
        arpe::ChordSlot{chordOf("Cmaj7"), 4.0f, static_cast<std::uint8_t>(arpe::kScaleTypeCount)};
    const auto rejected =
        arpe::ChordScaleSelector::select(invalidOverride, {}, {kC, false}, nullptr);
    CHECK(rejected.selectionSource == arpe::ChordScale::SelectionSource::ChordToneFallback);
    CHECK(rejected.overrideRejected);
}
