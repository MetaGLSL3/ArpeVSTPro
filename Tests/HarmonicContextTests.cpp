#include <catch2/catch_test_macros.hpp>

#include "Core/Improv/HarmonicContext.h"
#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SongPlan.h"
#include "Core/Theory/ChordParser.h"

namespace
{
arpe::AnalyzedProgression sourceOf(const char* progression)
{
    const auto parsed = arpe::ChordParser::parseProgression(progression);
    REQUIRE_FALSE(parsed.error.has_value());
    arpe::AnalyzedProgression source;
    source.progression = parsed.progression;
    source.analysis = arpe::KeyAnalyzer::analyze(source.progression);
    return source;
}

arpe::SongPlan songPlanOf(arpe::SongEnd end)
{
    using namespace arpe;
    SongPlan plan;
    plan.totalBars = 3;
    plan.targetBars = 3;
    plan.end = end;
    plan.meter = Meter{};
    plan.sections.push_back(
        SongSection{SectionType::Intro, 1, 0, 0.2f, 0.3f, TransitionKind::Cadence, 0});
    plan.sections.push_back(
        SongSection{SectionType::Chorus, 1, 0, 0.6f, 0.9f, TransitionKind::Cadence, 0});
    plan.sections.push_back(
        SongSection{SectionType::Outro, 1, 0, 0.4f, 0.2f, TransitionKind::Cadence, 0});
    plan.chords.push_back(SongChord{Chord{2, 2, ChordQuality::Minor7}, 0, 0.0f, 4.0f, 0,
                                    SongKey{2, SongMode::Dorian}, {}, ChordTransition::Repeat,
                                    static_cast<std::uint8_t>(ScaleType::Dorian)});
    plan.chords.push_back(SongChord{Chord{7, 7, ChordQuality::Dominant7}, 1, 0.0f, 4.0f, 1,
                                    SongKey{0, SongMode::Major}, {}, ChordTransition::DominantResolution,
                                    static_cast<std::uint8_t>(ScaleType::Altered)});
    plan.chords.push_back(SongChord{Chord{0, 0, ChordQuality::Major7}, 2, 0.0f, 4.0f, 2,
                                    SongKey{0, SongMode::Major}, {}, ChordTransition::DominantResolution,
                                    static_cast<std::uint8_t>(ScaleType::Ionian)});
    SongConductor::index(plan);
    return plan;
}
}

TEST_CASE("harmonic context follows progression and preserves chord intent", "[improv][harmony]")
{
    auto source = sourceOf("Dm7 G7(altered) Cmaj7");
    const arpe::SoundingNote sounding{4.0, 1.0, 64};
    arpe::HarmonicContext context;
    REQUIRE(arpe::HarmonicContextBuilder::build(source, nullptr, arpe::ImprovStyle::Bebop, false,
                                                 arpe::Meter{}, 4.0, &sounding, 1, context));

    CHECK(context.current == source.progression.slots[1].chord);
    CHECK(context.previous == source.progression.slots[0].chord);
    CHECK(context.next == source.progression.slots[2].chord);
    CHECK(context.hasPreviousChord);
    CHECK(context.hasNextChord);
    CHECK(context.hasResolution);
    CHECK(context.resolution == context.next);
    CHECK(context.scaleOverride == static_cast<std::uint8_t>(arpe::ScaleType::Altered));
    CHECK(context.scale.scale == arpe::ScaleType::Altered);
    CHECK(context.keyConfidence == source.analysis.keyConfidence[1]);
    CHECK(context.chordToneMask != 0);
    CHECK(context.guideToneMask != 0);
    CHECK(context.approvedTensionMask != 0);
    CHECK(context.simultaneousPitchClassMask == (1u << 4));
    CHECK(context.metricalWeight == arpe::Meter::kDownbeatWeight);
}

TEST_CASE("song harmonic context retains overrides, cadence, section and loop neighbours", "[improv][harmony]")
{
    auto source = sourceOf("Cmaj7:12");
    auto plan = songPlanOf(arpe::SongEnd::Loop);
    arpe::HarmonicContext context;
    REQUIRE(arpe::HarmonicContextBuilder::build(source, &plan, arpe::ImprovStyle::Bebop, false,
                                                 plan.meter, 4.0, nullptr, 0, context));

    CHECK(context.chordIndex == 1);
    CHECK(context.current == plan.chords[1].chord);
    CHECK(context.previous == plan.chords[0].chord);
    CHECK(context.next == plan.chords[2].chord);
    CHECK(context.hasResolution);
    CHECK(context.resolution == plan.chords[2].chord);
    CHECK(context.cadenceApproach);
    CHECK(context.cadenceArrival);
    CHECK(context.sectionCadence);
    CHECK(context.hasSongSection);
    CHECK(context.section == arpe::SectionType::Chorus);
    CHECK(context.scaleOverride == static_cast<std::uint8_t>(arpe::ScaleType::Altered));
    CHECK(context.scale.scale == arpe::ScaleType::Altered);

    REQUIRE(arpe::HarmonicContextBuilder::build(source, &plan, arpe::ImprovStyle::Bebop, false,
                                                 plan.meter, 8.0, nullptr, 0, context));
    CHECK(context.current == plan.chords[2].chord);
    CHECK(context.previous == plan.chords[1].chord);
    CHECK(context.next == plan.chords[0].chord);
    CHECK(context.section == arpe::SectionType::Outro);

    REQUIRE(arpe::HarmonicContextBuilder::build(source, &plan, arpe::ImprovStyle::Bebop, false,
                                                 plan.meter, 12.0, nullptr, 0, context));
    CHECK(context.chordIndex == 0);
    CHECK(context.cycle == 1);
    CHECK(context.previous == plan.chords[2].chord);
    CHECK(context.next == plan.chords[1].chord);
    CHECK(context.modulation);

    plan.end = arpe::SongEnd::Stop;
    CHECK(arpe::HarmonicContextBuilder::spanAt(source, &plan, 12.0).index == -1);
    CHECK_FALSE(arpe::HarmonicContextBuilder::build(source, &plan, arpe::ImprovStyle::Bebop, false,
                                                     plan.meter, 12.0, nullptr, 0, context));

    plan.end = arpe::SongEnd::HoldLastChord;
    REQUIRE(arpe::HarmonicContextBuilder::build(source, &plan, arpe::ImprovStyle::Bebop, false,
                                                 plan.meter, 16.0, nullptr, 0, context));
    CHECK(context.chordIndex == 2);
    CHECK(context.hasNextChord);
    CHECK(context.next == context.current);

    REQUIRE(arpe::HarmonicContextBuilder::build(source, &plan, arpe::ImprovStyle::Bebop, false,
                                                 plan.meter, 8.0, nullptr, 0, context));
    CHECK(context.hasNextChord);
    CHECK(context.next == context.current);
}

TEST_CASE("strict safety evaluates pitches against the song chord timeline", "[improv][harmony][safety]")
{
    auto source = sourceOf("Cmaj7:12");
    auto plan = songPlanOf(arpe::SongEnd::Stop);
    arpe::SafetyContext songContext;
    songContext.source = &source;
    songContext.songPlan = &plan;
    songContext.meter = plan.meter;
    songContext.low = 48;
    songContext.high = 84;

    arpe::SafetyContext progressionContext = songContext;
    progressionContext.songPlan = nullptr;
    const auto songMasks = songContext.masksAt(4.0);
    const auto progressionMasks = progressionContext.masksAt(4.0);
    int pitchClass = -1;
    for (int candidate = 0; candidate < arpe::kPitchClasses; ++candidate)
        if ((songMasks.allowed & (1u << candidate)) != 0 &&
            (progressionMasks.allowed & (1u << candidate)) == 0)
        {
            pitchClass = candidate;
            break;
        }
    REQUIRE(pitchClass >= 0);

    arpe::PlannedNote note;
    note.ppq = 4.0;
    note.length = 0.25f;
    note.note = static_cast<std::uint8_t>(60 + pitchClass);
    note.velocity = 90;
    CHECK(arpe::NoteSafetyGuard::classify(songContext, &note, 1, 0) == arpe::WrongNote::None);
    CHECK(arpe::NoteSafetyGuard::classify(progressionContext, &note, 1, 0) != arpe::WrongNote::None);

    arpe::PhraseRequest request;
    request.source = &source;
    request.songPlan = &plan;
    request.settings.meter = plan.meter;
    request.settings.phraseBars = 1;
    request.settings.safety = arpe::ImprovSafety::Strict;
    request.settings.low = 48;
    request.settings.high = 84;
    request.settings.seed = 7;
    request.style = arpe::styleProfile(arpe::ImprovStyle::Bebop);
    arpe::PhrasePlan phrase;
    arpe::PhrasePlanner::plan(request, arpe::PhraseSlot{1, 1, 2, 1}, phrase);
    REQUIRE(phrase.valid);
    for (std::size_t index = 0; index < phrase.notes.size(); ++index)
        CHECK(arpe::NoteSafetyGuard::classify(songContext, phrase.notes.begin(), phrase.notes.size(), index) ==
              arpe::WrongNote::None);

    arpe::PhrasePlan opening;
    arpe::PhrasePlanner::plan(request, arpe::PhraseSlot{0, 0, 1, 1}, opening);
    REQUIRE(opening.valid);
    for (const auto& planned : opening.notes)
        CHECK(planned.ppq >= 0.0);

    arpe::PhrasePlan ending;
    arpe::PhrasePlanner::plan(request, arpe::PhraseSlot{2, 2, 3, 1}, ending);
    REQUIRE(ending.valid);
    for (const auto& planned : ending.notes)
        CHECK(planned.ppq + static_cast<double>(planned.length) <= 12.0 + 1.0e-6);
}

TEST_CASE("progression context exposes modal vamp and slash bass intent", "[improv][harmony]")
{
    auto vampSource = sourceOf("Dm7 G7 Dm7 G7");
    arpe::HarmonicContext vamp;
    REQUIRE(arpe::HarmonicContextBuilder::build(vampSource, nullptr, arpe::ImprovStyle::Bebop, false,
                                                 arpe::Meter{}, 4.0, nullptr, 0, vamp));
    CHECK(vamp.vamp);
    CHECK(vamp.previous == vamp.next);
    CHECK(vamp.current != vamp.previous);

    auto slashSource = sourceOf("Cmaj7/D");
    arpe::HarmonicContext slash;
    REQUIRE(arpe::HarmonicContextBuilder::build(slashSource, nullptr, arpe::ImprovStyle::Bebop, false,
                                                 arpe::Meter{}, 0.0, nullptr, 0, slash));
    CHECK(slash.bassPitchClass == 2);
    CHECK((slash.chordToneMask & (1u << slash.bassPitchClass)) != 0);
}

TEST_CASE("harmonic context follows fractional chord lengths at exact changes", "[improv][harmony]")
{
    auto source = sourceOf("Cmaj7:1.5 Dm7:2.5 G7:4");
    arpe::HarmonicContext context;
    REQUIRE(arpe::HarmonicContextBuilder::build(source, nullptr, arpe::ImprovStyle::Bebop, false,
                                                 arpe::Meter{}, 1.5 - 1.0e-6, nullptr, 0, context));
    CHECK(context.current == source.progression.slots[0].chord);
    CHECK(context.chordEndPpq == 1.5);

    REQUIRE(arpe::HarmonicContextBuilder::build(source, nullptr, arpe::ImprovStyle::Bebop, false,
                                                 arpe::Meter{}, 1.5, nullptr, 0, context));
    CHECK(context.current == source.progression.slots[1].chord);
    CHECK(context.chordStartPpq == 1.5);
    CHECK(context.chordEndPpq == 4.0);

    REQUIRE(arpe::HarmonicContextBuilder::build(source, nullptr, arpe::ImprovStyle::Bebop, false,
                                                 arpe::Meter{}, 4.0, nullptr, 0, context));
    CHECK(context.current == source.progression.slots[2].chord);
    CHECK(context.chordStartPpq == 4.0);
}
