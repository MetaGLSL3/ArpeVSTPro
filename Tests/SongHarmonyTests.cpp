#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "Core/Song/HarmonyPlanner.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Theory/ChordQuality.h"

namespace
{
using arpe::CadenceTarget;
using arpe::Chord;
using arpe::ChordQuality;
using arpe::ChordTransition;
using arpe::HarmonyPlanner;
using arpe::ImprovStyle;
using arpe::SectionType;
using arpe::SongBuilder;
using arpe::SongChord;
using arpe::SongEnd;
using arpe::SongForm;
using arpe::SongInputs;
using arpe::SongKey;
using arpe::SongMode;
using arpe::SongPlan;

constexpr std::array<SongMode, arpe::kSongModeCount> kModes{SongMode::Major, SongMode::Minor, SongMode::Dorian,
                                                            SongMode::Mixolydian};
constexpr std::array<SongForm, 4> kGeneratedForms{SongForm::VerseChorus, SongForm::VerseChorusBridge, SongForm::Aaba,
                                                  SongForm::TwelveBarBlues};
constexpr double kTolerance = 1.0e-4;
constexpr double kMinimumSmoothShare = 0.95;
constexpr int kMaximumSmoothMovement = 8;

struct Allowed
{
    int interval;
    ChordQuality quality;
};

constexpr std::array<Allowed, 10> kChromatic{{
    {10, ChordQuality::Major},
    {8, ChordQuality::Major},
    {3, ChordQuality::Major},
    {2, ChordQuality::Dominant7},
    {4, ChordQuality::Dominant7},
    {5, ChordQuality::Minor},
    {5, ChordQuality::Minor7},
    {1, ChordQuality::Dominant7},
    {7, ChordQuality::Major},
    {7, ChordQuality::Dominant7},
}};

std::unique_ptr<SongPlan> planOf(const SongInputs& inputs)
{
    auto plan = std::make_unique<SongPlan>();
    SongBuilder::build(inputs, *plan);
    return plan;
}

int intervalOf(int pitchClass, int root)
{
    return ((pitchClass - root) % arpe::kPitchClasses + arpe::kPitchClasses) % arpe::kPitchClasses;
}

bool isAllowed(const SongChord& chord, bool blues)
{
    const auto scale = arpe::songKeyScaleMask(chord.key);
    if ((arpe::pitchClassMask(chord.chord) & ~scale) == 0)
        return true;
    const int interval = intervalOf(chord.chord.root, chord.key.root);
    if (blues && chord.chord.quality == ChordQuality::Dominant7 && (interval == 0 || interval == 5))
        return true;
    for (const auto& allowed : kChromatic)
        if (allowed.interval == interval && allowed.quality == chord.chord.quality)
            return true;
    return false;
}

struct SectionSpan
{
    std::size_t first;
    std::size_t last;
};

std::vector<SectionSpan> spansOf(const SongPlan& plan)
{
    std::vector<SectionSpan> spans(plan.sections.size(), SectionSpan{0, 0});
    std::vector<bool> seen(plan.sections.size(), false);
    for (std::size_t index = 0; index < plan.chords.size(); ++index)
    {
        const auto section = plan.chords[index].sectionIndex;
        if (!seen[section])
            spans[section].first = index;
        seen[section] = true;
        spans[section].last = index;
    }
    return spans;
}

std::vector<SongInputs> sequenceVariety()
{
    std::vector<SongInputs> all;
    for (const auto form : kGeneratedForms)
        for (int verses = 1; verses <= 3; ++verses)
            for (int choruses = 0; choruses <= 4; ++choruses)
                for (const bool extras : {false, true})
                {
                    SongInputs inputs;
                    inputs.settings.form = form;
                    inputs.settings.verses = verses;
                    inputs.settings.choruses = choruses;
                    inputs.settings.preChorus = extras;
                    inputs.settings.breakdown = extras;
                    inputs.settings.bridges = extras ? 2 : 1;
                    inputs.settings.style = extras ? ImprovStyle::Rock : ImprovStyle::Pop;
                    all.push_back(inputs);
                }
    return all;
}
}

TEST_CASE("the cadence rules follow the table", "[song][harmony]")
{
    const SongKey key{0, SongMode::Major};
    const Chord tonic{0, 0, ChordQuality::Major};
    const Chord second{2, 2, ChordQuality::Minor};
    const auto rule = [&key](SectionType from, std::optional<SectionType> to, std::optional<Chord> first = {}) {
        return HarmonyPlanner::cadenceRule(from, to, first, key);
    };
    CHECK(rule(SectionType::Intro, SectionType::Verse, tonic) == CadenceTarget::DominantOrSeventh);
    CHECK(rule(SectionType::Intro, SectionType::Verse, Chord{9, 9, ChordQuality::Minor7}) ==
          CadenceTarget::DominantOrSeventh);
    CHECK(rule(SectionType::Intro, SectionType::Verse, second) == CadenceTarget::Unchanged);
    CHECK(rule(SectionType::Verse, SectionType::Chorus) == CadenceTarget::Dominant);
    CHECK(rule(SectionType::Verse, SectionType::Verse) == CadenceTarget::SeventhOrSubdominant);
    CHECK(rule(SectionType::Verse, SectionType::PreChorus) == CadenceTarget::Unchanged);
    CHECK(rule(SectionType::PreChorus, SectionType::Chorus) == CadenceTarget::DominantOrSeventh);
    CHECK(rule(SectionType::Chorus, SectionType::Verse) == CadenceTarget::Tonic);
    CHECK(rule(SectionType::Chorus, SectionType::Chorus) == CadenceTarget::Dominant);
    CHECK(rule(SectionType::Chorus, SectionType::Bridge) == CadenceTarget::TonicOrSubdominant);
    CHECK(rule(SectionType::Bridge, SectionType::Chorus) == CadenceTarget::DominantSeventh);
    CHECK(rule(SectionType::Bridge, SectionType::Solo) == CadenceTarget::DominantSeventh);
    CHECK(rule(SectionType::Solo, SectionType::Chorus) == CadenceTarget::DominantSeventh);
    CHECK(rule(SectionType::Solo, SectionType::Outro) == CadenceTarget::DominantSeventh);
    CHECK(rule(SectionType::Chorus, SectionType::Outro) == CadenceTarget::Tonic);
    for (int from = 0; from < arpe::kSectionTypeCount; ++from)
    {
        CHECK(rule(static_cast<SectionType>(from), SectionType::Breakdown) == CadenceTarget::Unchanged);
        if (static_cast<SectionType>(from) != SectionType::Breakdown)
            CHECK(rule(SectionType::Breakdown, static_cast<SectionType>(from)) == CadenceTarget::Dominant);
    }
    CHECK(rule(SectionType::Outro, std::nullopt) == CadenceTarget::Tonic);

    CHECK(HarmonyPlanner::satisfies(Chord{7, 7, ChordQuality::Major}, CadenceTarget::Dominant, key, false));
    CHECK_FALSE(HarmonyPlanner::satisfies(Chord{7, 7, ChordQuality::Dominant7}, CadenceTarget::Dominant, key, false));
    CHECK(
        HarmonyPlanner::satisfies(Chord{5, 5, ChordQuality::Major7}, CadenceTarget::SeventhOrSubdominant, key, false));
    CHECK(HarmonyPlanner::cadenceChord(CadenceTarget::Tonic, key, Chord{7, 7, ChordQuality::Dominant7}, false) ==
          Chord{0, 0, ChordQuality::Major7});
    CHECK(HarmonyPlanner::cadenceChord(CadenceTarget::Dominant, SongKey{9, SongMode::Minor}, second, false) ==
          Chord{4, 4, ChordQuality::Major});
}

TEST_CASE("every section boundary of the phase 48 sequences obeys the cadence table", "[song][harmony]")
{
    std::set<std::pair<int, int>> pairs;
    for (const auto& inputs : sequenceVariety())
    {
        const auto plan = planOf(inputs);
        const auto spans = spansOf(*plan);
        for (std::size_t section = 0; section + 1 < plan->sections.size(); ++section)
        {
            const auto from = plan->sections[section].type;
            const auto to = plan->sections[section + 1].type;
            pairs.insert({static_cast<int>(from), static_cast<int>(to)});
            const auto& last = plan->chords[spans[section].last];
            const auto& next = plan->chords[spans[section + 1].first];
            INFO("form " << static_cast<int>(inputs.settings.form) << " section " << section);
            const auto target = HarmonyPlanner::cadenceRule(from, to, next.chord, next.key);
            CHECK(HarmonyPlanner::satisfies(last.chord, target, last.key, plan->blues));
            CHECK(last.lengthInBeats > 0.0f);
        }
    }
    CHECK(pairs.size() >= 12);
}

TEST_CASE("the last chord of every plan is the tonic chord of the key", "[song][harmony]")
{
    for (int root = 0; root < arpe::kPitchClasses; ++root)
        for (const auto mode : kModes)
            for (int style = 0; style < arpe::kImprovStyleCount; ++style)
            {
                INFO("root " << root << " mode " << static_cast<int>(mode) << " style " << style);
                SongInputs inputs;
                inputs.settings.key = SongKey{static_cast<std::uint8_t>(root), mode};
                inputs.settings.style = static_cast<ImprovStyle>(style);
                const auto plan = planOf(inputs);
                REQUIRE(plan->chords.size() > 0);
                const auto& last = plan->chords[plan->chords.size() - 1];
                CHECK(HarmonyPlanner::isTonic(last.chord, inputs.settings.key, plan->blues));
                CHECK(last.startBar == plan->totalBars - 1);
                CHECK(last.startBeat == 0.0f);
                CHECK(std::abs(last.lengthInBeats - inputs.meter.beatsPerBar()) < kTolerance);
                for (const auto& chord : plan->chords)
                    CHECK(isAllowed(chord, plan->blues));
            }
}

TEST_CASE("the final chord lasts the whole last bar in every meter when the song stops", "[song][harmony]")
{
    for (int kind = 0; kind < arpe::kMeterCount; ++kind)
    {
        SongInputs inputs;
        inputs.meter = arpe::Meter{static_cast<arpe::MeterKind>(kind)};
        const auto plan = planOf(inputs);
        const auto& last = plan->chords[plan->chords.size() - 1];
        INFO("meter " << kind);
        CHECK(last.startBar == plan->totalBars - 1);
        CHECK(last.startBeat == 0.0f);
        CHECK(std::abs(last.lengthInBeats - inputs.meter.beatsPerBar()) < kTolerance);
    }
}

TEST_CASE("next chord follows the end behaviour of the song", "[song][harmony]")
{
    SongInputs inputs;
    inputs.settings.key = SongKey{2, SongMode::Major};
    auto plan = planOf(inputs);
    const auto last = plan->chords.size() - 1;
    CHECK(HarmonyPlanner::nextChord(*plan, 0) == plan->chords[1].chord);
    CHECK(HarmonyPlanner::nextChord(*plan, last) == Chord{2, 2, ChordQuality::Major});

    inputs.settings.end = SongEnd::Loop;
    plan = planOf(inputs);
    CHECK(HarmonyPlanner::nextChord(*plan, plan->chords.size() - 1) == plan->chords[0].chord);

    inputs.settings.end = SongEnd::HoldLastChord;
    plan = planOf(inputs);
    const auto& held = plan->chords[plan->chords.size() - 1];
    CHECK(HarmonyPlanner::nextChord(*plan, plan->chords.size() - 1) == held.chord);
    CHECK(HarmonyPlanner::isTonic(held.chord, inputs.settings.key, false));
}

TEST_CASE("beats until change is exact at every beat of a 90-bar plan", "[song][harmony]")
{
    for (const auto end : {SongEnd::Stop, SongEnd::Loop, SongEnd::HoldLastChord})
    {
        SongInputs inputs;
        inputs.settings.end = end;
        const auto plan = planOf(inputs);
        REQUIRE(plan->totalBars == 90);
        const double beatsPerBar = inputs.meter.beatsPerBar();
        const double songBeats = plan->totalBars * beatsPerBar;

        std::vector<double> starts;
        for (const auto& chord : plan->chords)
            starts.push_back(chord.startBar * beatsPerBar + static_cast<double>(chord.startBeat));

        const auto expectedAt = [&](std::size_t index, double absolute) {
            const auto count = plan->chords.size();
            for (std::size_t next = index + 1; next < count; ++next)
                if (!(plan->chords[next].chord == plan->chords[index].chord))
                    return starts[next] - absolute;
            if (end != SongEnd::Loop)
                return songBeats - absolute;
            for (std::size_t next = 0; next <= index; ++next)
                if (!(plan->chords[next].chord == plan->chords[index].chord))
                    return songBeats + starts[next] - absolute;
            return 2.0 * songBeats - absolute;
        };

        std::size_t index = 0;
        for (double beat = 0.0; beat < songBeats; beat += 1.0)
        {
            while (index + 1 < plan->chords.size() && starts[index + 1] <= beat + kTolerance)
                ++index;
            INFO("end " << static_cast<int>(end) << " beat " << beat);
            CHECK(std::abs(HarmonyPlanner::beatsUntilChange(*plan, index, beat - starts[index]) -
                           expectedAt(index, beat)) < kTolerance);
        }
    }
}

TEST_CASE("transposing the base note transposes every chord and keeps the transitions", "[song][harmony]")
{
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (const auto mode : kModes)
        {
            SongInputs inputs;
            inputs.settings.style = static_cast<ImprovStyle>(style);
            inputs.settings.key = SongKey{0, mode};
            const auto reference = planOf(inputs);
            for (int shift = 1; shift < arpe::kPitchClasses; ++shift)
            {
                inputs.settings.key = SongKey{static_cast<std::uint8_t>(shift), mode};
                const auto moved = planOf(inputs);
                REQUIRE(moved->chords.size() == reference->chords.size());
                for (std::size_t index = 0; index < moved->chords.size(); ++index)
                {
                    const auto& a = reference->chords[index];
                    const auto& b = moved->chords[index];
                    CHECK(b.chord.root == (a.chord.root + shift) % arpe::kPitchClasses);
                    CHECK(b.chord.bass == (a.chord.bass + shift) % arpe::kPitchClasses);
                    CHECK(b.chord.quality == a.chord.quality);
                    CHECK(b.transition == a.transition);
                    CHECK(b.function.interval == a.function.interval);
                }
            }
        }
}

TEST_CASE("chord changes are classified by their root motion", "[song][harmony]")
{
    const SongKey key{0, SongMode::Major};
    const auto chord = [&key](int root, ChordQuality quality) {
        return SongChord{
            Chord{static_cast<std::uint8_t>(root), static_cast<std::uint8_t>(root), quality}, 0, 0.0f, 4.0f, 0, key};
    };
    CHECK(HarmonyPlanner::classify(chord(7, ChordQuality::Dominant7), chord(0, ChordQuality::Major)) ==
          ChordTransition::DominantResolution);
    CHECK(HarmonyPlanner::classify(chord(5, ChordQuality::Major), chord(0, ChordQuality::Major)) ==
          ChordTransition::Plagal);
    CHECK(HarmonyPlanner::classify(chord(7, ChordQuality::Major), chord(9, ChordQuality::Minor)) ==
          ChordTransition::Deceptive);
    CHECK(HarmonyPlanner::classify(chord(0, ChordQuality::Major), chord(2, ChordQuality::Minor)) ==
          ChordTransition::StepUp);
    CHECK(HarmonyPlanner::classify(chord(5, ChordQuality::Major), chord(4, ChordQuality::Minor)) ==
          ChordTransition::StepDown);
    CHECK(HarmonyPlanner::classify(chord(0, ChordQuality::Major), chord(8, ChordQuality::Major)) ==
          ChordTransition::Chromatic);
    CHECK(HarmonyPlanner::classify(chord(0, ChordQuality::Major), chord(0, ChordQuality::Major7)) ==
          ChordTransition::Repeat);
    auto shifted = chord(9, ChordQuality::Dominant7);
    shifted.key = SongKey{2, SongMode::Major};
    CHECK(HarmonyPlanner::classify(chord(0, ChordQuality::Major), shifted) == ChordTransition::Pivot);
}

TEST_CASE("modulation lifts the bridge and the last chorus through a pivot dominant", "[song][harmony]")
{
    SongInputs inputs;
    inputs.settings.style = ImprovStyle::Pop;
    inputs.settings.key = SongKey{0, SongMode::Major};
    auto plan = planOf(inputs);
    for (const auto& section : plan->sections)
        CHECK(section.keyShift == 0);

    inputs.modulation = true;
    plan = planOf(inputs);
    const auto spans = spansOf(*plan);
    int shifted = 0;
    for (std::size_t section = 0; section < plan->sections.size(); ++section)
    {
        const auto& current = plan->sections[section];
        const bool lastChorus = current.type == SectionType::Chorus && current.repeatIndex == 2;
        const bool bridge = current.type == SectionType::Bridge;
        CHECK(current.keyShift == (lastChorus || bridge ? HarmonyPlanner::kModulationShift : 0));
        if (section == 0)
            continue;
        const auto& previous = plan->chords[spans[section - 1].last];
        const auto& first = plan->chords[spans[section].first];
        if (!(previous.key == first.key) || current.keyShift != plan->sections[section - 1].keyShift)
        {
            ++shifted;
            const SongKey newKey = HarmonyPlanner::sectionKey(inputs.settings.key, current);
            CHECK(previous.chord == HarmonyPlanner::dominantSeventh(newKey));
            CHECK(previous.key == newKey);
        }
    }
    CHECK(shifted >= 3);
    for (const auto& chord : plan->chords)
        CHECK(isAllowed(chord, false));

    for (const auto form : {SongForm::Aaba, SongForm::TwelveBarBlues})
    {
        inputs.settings.form = form;
        plan = planOf(inputs);
        for (const auto& section : plan->sections)
            CHECK(section.keyShift == 0);
    }
    inputs.settings.form = SongForm::VerseChorusBridge;
    inputs.settings.style = ImprovStyle::Bebop;
    plan = planOf(inputs);
    for (const auto& section : plan->sections)
        CHECK(section.keyShift == 0);
}

TEST_CASE("the voices are led through the whole song without a reset at section boundaries", "[song][harmony]")
{
    const arpe::VoicingSettings settings{};
    int changes = 0;
    int smooth = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        SongInputs inputs;
        inputs.settings.style = static_cast<ImprovStyle>(style);
        const auto plan = planOf(inputs);
        const auto voicings = HarmonyPlanner::voiceChain(*plan, settings);
        REQUIRE(voicings.size() == plan->chords.size());
        arpe::VoiceLeader leader;
        for (std::size_t index = 1; index < voicings.size(); ++index)
        {
            const arpe::VoiceLeadingRequest request{voicings[index - 1],
                                                    plan->chords[index - 1].chord,
                                                    plan->chords[index].chord,
                                                    settings.low,
                                                    settings.high,
                                                    settings.mode,
                                                    settings.temperature,
                                                    settings.seed + index,
                                                    HarmonyPlanner::kSongRegisterPull};
            const auto expected = leader.solve(request).target;
            REQUIRE(expected.size() == voicings[index].size());
            int movement = 0;
            for (std::size_t voice = 0; voice < expected.size(); ++voice)
            {
                CHECK(voicings[index][voice] == expected[voice]);
                movement += std::abs(voicings[index][voice] - voicings[index - 1][voice]);
            }
            if (plan->chords[index].chord == plan->chords[index - 1].chord)
                continue;
            ++changes;
            smooth += movement <= kMaximumSmoothMovement ? 1 : 0;
        }
    }
    CHECK(static_cast<double>(smooth) >= kMinimumSmoothShare * changes);
}
