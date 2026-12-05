#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "Core/Band/BassEngine.h"
#include "Core/Band/CompEngine.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Song/SectionProfile.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Song/TransitionEffects.h"
#include "Core/Song/TransitionPlanner.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::DrumTransition;
using arpe::SectionType;
using arpe::SongPlan;
using arpe::SongSection;
using arpe::TransitionEffects;
using arpe::TransitionKind;
using arpe::TransitionNote;
using arpe::TransitionPlanner;
using arpe::TransitionWindow;

constexpr double kBeatsPerBar = 4.0;
constexpr double kEpsilon = 1.0e-9;
constexpr double kBlockBeats = 0.75;
constexpr int kSectionBars = 4;
constexpr int kPitchClassCount = 12;
constexpr int kVoicesOctave = 60;
constexpr int kBassOctave = 36;
constexpr std::uint8_t kVelocity = 90;

struct RenderedNote
{
    arpe::PartId part;
    double ppq;
    float length;
    int pitch;
};

template <typename Vector> Vector vectorOf(std::initializer_list<int> pitches)
{
    Vector result;
    for (const int pitch : pitches)
        result.push_back(pitch);
    return result;
}

TransitionKind expectedKind(SectionType from, SectionType to)
{
    using S = SectionType;
    if (to == S::Breakdown)
        return TransitionKind::HardCut;
    if (from == S::Breakdown)
        return TransitionKind::Riser;
    const std::pair<S, S> pair{from, to};
    if (pair == std::pair{S::Verse, S::Verse})
        return TransitionKind::HardCut;
    if (pair == std::pair{S::Verse, S::PreChorus})
        return TransitionKind::None;
    if (pair == std::pair{S::PreChorus, S::Chorus})
        return TransitionKind::SnareBuild;
    if (pair == std::pair{S::Chorus, S::Bridge})
        return TransitionKind::StopTime;
    if (pair == std::pair{S::Bridge, S::Chorus})
        return TransitionKind::Riser;
    if (pair == std::pair{S::Bridge, S::Solo})
        return TransitionKind::Pickup;
    return TransitionKind::DrumFill;
}

std::vector<arpe::SongInputs> sequenceVariety()
{
    std::vector<arpe::SongInputs> all;
    for (const auto form : {arpe::SongForm::VerseChorus, arpe::SongForm::VerseChorusBridge, arpe::SongForm::Aaba,
                            arpe::SongForm::TwelveBarBlues})
        for (int verses = 1; verses <= 3; ++verses)
            for (int choruses = 0; choruses <= 4; ++choruses)
                for (const bool extras : {false, true})
                {
                    arpe::SongInputs inputs;
                    inputs.settings.form = form;
                    inputs.settings.verses = verses;
                    inputs.settings.choruses = choruses;
                    inputs.settings.preChorus = extras;
                    inputs.settings.breakdown = extras;
                    inputs.settings.solos = extras ? 1 : 0;
                    inputs.settings.bridges = extras ? 2 : 1;
                    all.push_back(inputs);
                }
    return all;
}

std::unique_ptr<SongPlan> planOf(std::initializer_list<SectionType> types)
{
    std::vector<SongSection> sections;
    for (const auto type : types)
    {
        SongSection section{};
        section.type = type;
        section.bars = kSectionBars;
        sections.push_back(section);
    }
    arpe::SectionProfile::assignIntensities(sections);
    TransitionPlanner::assign(sections);
    auto plan = std::make_unique<SongPlan>();
    for (const auto& section : sections)
        plan->sections.push_back(section);
    plan->totalBars = static_cast<std::uint16_t>(sections.size() * kSectionBars);
    return plan;
}

std::vector<RenderedNote> renderArp(const arpe::ArpSettings& settings, const TransitionWindow& window, double start,
                                    double end)
{
    const auto chord = vectorOf<arpe::VoiceNotes>({60, 64, 67});
    std::vector<RenderedNote> notes;
    for (double from = start; from < end; from += kBlockBeats)
        TransitionEffects::generateArp(
            settings, window, from, std::min(end, from + kBlockBeats), [&](double) { return chord; },
            [&](const arpe::NoteEvent& event) {
                notes.push_back({arpe::PartId::Arp, event.ppq, event.lengthBeats, event.note});
            });
    return notes;
}

template <typename Note>
void keepShaped(const TransitionWindow& window, arpe::PartId part, const Note& note, std::vector<RenderedNote>& out)
{
    float length = note.length;
    if (TransitionEffects::shape(window, note.ppq, length))
        out.push_back({part, note.ppq, length, note.pitch});
}

std::vector<RenderedNote> renderBand(const TransitionWindow& window, double start, double end)
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    std::vector<RenderedNote> notes;

    arpe::ArpSettings arp;
    arp.rate = arpe::GridRate::Sixteenth;
    for (const auto& note : renderArp(arp, window, start, end))
        notes.push_back(note);

    arpe::BassSettings bass;
    bass.style = arpe::BassStyle::Walking;
    arpe::BassEngine::generate(bass, *package.data, start, end, [&](const arpe::BassNote& note) {
        keepShaped(window, arpe::PartId::Bass, note, notes);
    });

    arpe::CompSettings compSettings;
    compSettings.density = 1.0f;
    arpe::CompEngine comp;
    comp.prepare(compSettings, *package.data);
    comp.generate(compSettings, *package.data, start, end,
                  [&](const arpe::CompNote& note) { keepShaped(window, arpe::PartId::Comp, note, notes); });

    arpe::DrumSettings drums;
    drums.groove = arpe::DrumGroove::Rock;
    arpe::DrumEngine::generate(
        drums, start, end, [&](const arpe::DrumNote& note) { keepShaped(window, arpe::PartId::Drums, note, notes); });
    return notes;
}

std::vector<double> onsetsOf(const std::vector<RenderedNote>& notes)
{
    std::set<double> unique;
    for (const auto& note : notes)
        unique.insert(note.ppq);
    return {unique.begin(), unique.end()};
}

bool isChordTone(const arpe::Chord& chord, int pitch)
{
    return (arpe::pitchClassMask(chord) >> (pitch % kPitchClassCount) & 1u) != 0;
}
}

TEST_CASE("the transition table covers every boundary of the generated sequences", "[song][transition]")
{
    std::set<std::pair<SectionType, SectionType>> seen;
    for (const auto& inputs : sequenceVariety())
    {
        auto plan = std::make_unique<SongPlan>();
        arpe::SongBuilder::build(inputs, *plan);
        const auto& sections = plan->sections;
        REQUIRE(sections.size() > 0);
        for (std::size_t index = 0; index + 1 < sections.size(); ++index)
        {
            const auto from = sections[index].type;
            const auto to = sections[index + 1].type;
            seen.insert({from, to});
            INFO("boundary " << static_cast<int>(from) << " -> " << static_cast<int>(to));
            CHECK(sections[index].transitionOut == expectedKind(from, to));
            CHECK(sections[index].transitionOut == TransitionPlanner::specOf(*plan, index).kind);
        }
        CHECK(sections[sections.size() - 1].transitionOut == TransitionKind::Cadence);
    }
    CHECK(seen.size() >= 10);
}

TEST_CASE("the transition rules match the table placements", "[song][transition]")
{
    using S = SectionType;
    CHECK(TransitionPlanner::rule(S::Intro, S::Verse).drums == DrumTransition::ShortFill);
    CHECK(TransitionPlanner::rule(S::Verse, S::Verse).drums == DrumTransition::LightFill);
    CHECK(TransitionPlanner::rule(S::Verse, S::Chorus).drums == DrumTransition::HalfBarFill);
    CHECK(TransitionPlanner::rule(S::Solo, S::Chorus).drums == DrumTransition::FullBarFill);
    CHECK(TransitionPlanner::rule(S::Bridge, S::Chorus).drums == DrumTransition::SnareBuild);

    const auto stop = TransitionPlanner::rule(S::Chorus, S::Bridge);
    CHECK(stop.silentLastBeat);
    CHECK(stop.crashOnNextDownbeat);
    CHECK(TransitionPlanner::rule(S::Verse, S::Breakdown).silentLastBeat);
    CHECK(TransitionPlanner::rule(S::Breakdown, S::Verse).kind == TransitionKind::Riser);
    CHECK(TransitionPlanner::cadence().kind == TransitionKind::Cadence);

    CHECK(TransitionPlanner::spanBeats(TransitionPlanner::rule(S::Intro, S::Verse), kBeatsPerBar, 8) == 1.0);
    CHECK(TransitionPlanner::spanBeats(TransitionPlanner::rule(S::Verse, S::Chorus), kBeatsPerBar, 8) == 2.0);
    CHECK(TransitionPlanner::spanBeats(TransitionPlanner::rule(S::Solo, S::Chorus), kBeatsPerBar, 8) == 4.0);
    CHECK(TransitionPlanner::spanBeats(TransitionPlanner::rule(S::PreChorus, S::Chorus), kBeatsPerBar, 8) == 8.0);
    CHECK(TransitionPlanner::spanBeats(TransitionPlanner::rule(S::PreChorus, S::Chorus), kBeatsPerBar, 1) == 4.0);
}

TEST_CASE("a large intensity jump upgrades a short fill to a half-bar fill", "[song][transition]")
{
    using S = SectionType;
    const auto small = TransitionPlanner::choose(S::Intro, S::Verse, 0.0f);
    CHECK(small.drums == DrumTransition::ShortFill);
    CHECK(small.spanBeats == 1);
    const auto large = TransitionPlanner::choose(S::Chorus, S::Verse, -TransitionPlanner::kFillUpgradeJump);
    CHECK(large.kind == TransitionKind::DrumFill);
    CHECK(large.drums == DrumTransition::HalfBarFill);
    CHECK(large.spanBeats == 2);
    CHECK(TransitionPlanner::choose(S::Verse, S::Verse, 0.5f).drums == DrumTransition::LightFill);
}

TEST_CASE("a stop-time bar is silent on its last beat for every part", "[song][transition]")
{
    const auto plan = planOf({SectionType::Chorus, SectionType::Bridge});
    REQUIRE(plan->sections[0].transitionOut == TransitionKind::StopTime);
    const auto window = TransitionPlanner::windowOf(*plan, 0, kBeatsPerBar);
    const double barline = kSectionBars * kBeatsPerBar;
    REQUIRE(window.end == barline);

    const double lastBarStart = barline - kBeatsPerBar;
    const auto notes = renderBand(window, lastBarStart, barline);
    std::set<arpe::PartId> parts;
    for (const auto& note : notes)
    {
        INFO("part " << static_cast<int>(note.part) << " at " << note.ppq);
        parts.insert(note.part);
        CHECK(note.ppq < barline - TransitionEffects::kLastBeat);
        CHECK(note.ppq + note.length <= barline - TransitionEffects::kLastBeat + kEpsilon);
    }
    CHECK(parts.size() == 4);
}

TEST_CASE("a hard cut releases every note at the barline", "[song][transition]")
{
    const auto plan = planOf({SectionType::Verse, SectionType::Verse});
    REQUIRE(plan->sections[0].transitionOut == TransitionKind::HardCut);
    const auto window = TransitionPlanner::windowOf(*plan, 0, kBeatsPerBar);
    const double barline = kSectionBars * kBeatsPerBar;
    float length = 3.0f;
    CHECK(TransitionEffects::shape(window, barline - 1.0, length));
    CHECK(std::abs(length - 1.0f) < 1.0e-6f);
    for (const auto& note : renderBand(window, barline - kBeatsPerBar, barline))
        CHECK(note.ppq + note.length <= barline + kEpsilon);
}

TEST_CASE("a riser doubles the arpeggio rate in its bars only", "[song][transition]")
{
    const auto plan = planOf({SectionType::Bridge, SectionType::Chorus});
    REQUIRE(plan->sections[0].transitionOut == TransitionKind::Riser);
    const auto window = TransitionPlanner::windowOf(*plan, 0, kBeatsPerBar);
    const double barline = kSectionBars * kBeatsPerBar;
    REQUIRE(window.start == barline - 2 * kBeatsPerBar);

    for (const auto rate : {arpe::GridRate::Eighth, arpe::GridRate::Quarter, arpe::GridRate::ThirtySecond})
    {
        arpe::ArpSettings settings;
        settings.rate = rate;
        const double base = arpe::Grid{rate, 0.0}.stepLength();
        const auto onsets = onsetsOf(renderArp(settings, window, 0.0, barline + kBeatsPerBar));
        REQUIRE(onsets.size() > 2);
        for (std::size_t index = 1; index < onsets.size(); ++index)
        {
            const double gap = onsets[index] - onsets[index - 1];
            const bool inside = TransitionEffects::isRiser(window, onsets[index - 1]);
            INFO("rate " << static_cast<int>(rate) << " onset " << onsets[index - 1]);
            CHECK(std::abs(gap - (inside ? base / TransitionEffects::kRiserRateFactor : base)) < kEpsilon);
        }
        for (const auto& note : renderArp(settings, window, 0.0, barline))
            CHECK(note.ppq + note.length <= barline + kEpsilon);
    }

    const auto voicing = vectorOf<arpe::CompChord>({52, 55, 60, 64});
    std::vector<TransitionNote> rising;
    TransitionEffects::riserComp(voicing, barline - kBeatsPerBar, kBeatsPerBar, arpe::CompSettings::kDefaultHigh,
                                 kVelocity, [&](const TransitionNote& note) { rising.push_back(note); });
    REQUIRE(rising.size() == 4 * voicing.size());
    for (std::size_t beat = 1; beat < 4; ++beat)
        CHECK(rising[beat * voicing.size()].pitch > rising[(beat - 1) * voicing.size()].pitch);
    CHECK(std::abs(rising.back().ppq + rising.back().length - barline) < kEpsilon);
}

TEST_CASE("a pickup plays the approach note and the next chord an eighth early", "[song][transition]")
{
    constexpr double kBarEnd = 16.0;
    constexpr int kNextRoot = 43;
    std::vector<TransitionNote> bass;
    TransitionEffects::bassPickup(kNextRoot, kBarEnd, kVelocity,
                                  [&](const TransitionNote& note) { bass.push_back(note); });
    REQUIRE(bass.size() == 2);
    CHECK(bass[0].ppq == kBarEnd - 1.0);
    CHECK(bass[0].pitch == kNextRoot - 1);
    CHECK(bass[1].ppq == kBarEnd - 0.5);
    CHECK(bass[1].pitch == kNextRoot);

    std::vector<TransitionNote> comp;
    TransitionEffects::compPickup(vectorOf<arpe::CompChord>({55, 59, 62, 65}), kBarEnd, kVelocity,
                                  [&](const TransitionNote& note) { comp.push_back(note); });
    REQUIRE(comp.size() == 4);
    for (const auto& note : comp)
        CHECK(note.ppq == kBarEnd - 0.5);
}

TEST_CASE("the final bar plays the tonic on every active part and nothing after it", "[song][transition]")
{
    arpe::SongInputs inputs;
    inputs.settings.form = arpe::SongForm::VerseChorus;
    auto plan = std::make_unique<SongPlan>();
    arpe::SongBuilder::build(inputs, *plan);
    const std::size_t last = plan->sections.size() - 1;
    REQUIRE(plan->sections[last].type == SectionType::Outro);
    REQUIRE(plan->sections[last].transitionOut == TransitionKind::Cadence);

    const double songEnd = plan->totalBars * kBeatsPerBar;
    const double finalBar = songEnd - kBeatsPerBar;
    const auto window = TransitionPlanner::windowOf(*plan, last, kBeatsPerBar);
    CHECK(window.end == songEnd);
    CHECK(window.start == finalBar);

    const auto tonic = plan->chords[plan->chords.size() - 1].chord;
    CHECK(tonic.root == plan->key.root);
    const auto mask = arpe::pitchClassMask(tonic);
    std::vector<int> voices;
    for (int pitchClass = 0; pitchClass < kPitchClassCount; ++pitchClass)
        if ((mask >> pitchClass & 1u) != 0)
            voices.push_back(kVoicesOctave + pitchClass);
    const auto compVoicing = arpe::CompEngine::place(tonic, arpe::CompVoicing::Triad, arpe::CompSettings::kDefaultLow,
                                                     arpe::CompSettings::kDefaultHigh);

    std::vector<RenderedNote> notes;
    const auto collect = [&](arpe::PartId part) {
        return
            [&notes, part](const TransitionNote& note) { notes.push_back({part, note.ppq, note.length, note.pitch}); };
    };
    TransitionEffects::cadenceChord(voices, finalBar, kBeatsPerBar, kVelocity, collect(arpe::PartId::Voices));
    TransitionEffects::cadenceChord(std::vector<int>{kBassOctave + tonic.root}, finalBar, kBeatsPerBar, kVelocity,
                                    collect(arpe::PartId::Bass));
    TransitionEffects::cadenceChord(compVoicing, finalBar, kBeatsPerBar, kVelocity, collect(arpe::PartId::Comp));
    TransitionEffects::cadenceDrums(finalBar, collect(arpe::PartId::Drums));

    std::set<arpe::PartId> parts;
    for (const auto& note : notes)
    {
        parts.insert(note.part);
        CHECK(note.ppq == finalBar);
        if (note.part != arpe::PartId::Drums)
        {
            CHECK(isChordTone(tonic, note.pitch));
            CHECK(std::abs(note.ppq + note.length - songEnd) < kEpsilon);
        }
        else
            CHECK(std::abs(note.ppq + note.length - finalBar - arpe::DrumEngine::kHitLength) < kEpsilon);
    }
    CHECK(parts.size() == 4);

    CHECK(renderBand(window, songEnd, songEnd + kBeatsPerBar).empty());
    for (const auto& note : renderBand(window, finalBar, songEnd))
        CHECK(note.ppq + note.length <= songEnd + kEpsilon);
}
