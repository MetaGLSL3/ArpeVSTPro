#include <catch2/catch_test_macros.hpp>

#include <array>
#include <string>

#include "Core/Improv/ImprovMetrics.h"
#include "Core/Theory/ChordParser.h"

namespace
{
arpe::AnalyzedProgression analysed(const char* progressionText)
{
    const auto parsed = arpe::ChordParser::parseProgression(progressionText);
    REQUIRE_FALSE(parsed.error.has_value());
    arpe::AnalyzedProgression source;
    source.progression = parsed.progression;
    source.progression.revision = 1;
    source.analysis = arpe::KeyAnalyzer::analyze(source.progression);
    return source;
}

arpe::MetricWindow window(double endPpq)
{
    arpe::MetricWindow result;
    result.endPpq = endPpq;
    result.low = 48;
    result.high = 84;
    return result;
}
}

TEST_CASE("improv metrics classify note duration across chord changes", "[improv][metrics]")
{
    const auto source = analysed("Cmaj7:2 G7:2");
    const std::array<arpe::MetricNote, 1> notes{{{1.0, 2.0, 60, 0, true, true}}};
    const auto report = arpe::ImprovMetrics::analyse(notes.data(), notes.size(), source, window(4.0));

    CHECK(report.onsetRoleCounts[static_cast<std::size_t>(arpe::NoteClass::ChordTone)] == 1);
    CHECK(report.durationRoleBeats[static_cast<std::size_t>(arpe::NoteClass::ChordTone)] == 1.0);
    CHECK(report.durationRoleBeats[static_cast<std::size_t>(arpe::NoteClass::Tension)] == 1.0);
    CHECK(report.stableDurationBeats == 1.0);
    CHECK(report.harmonicCompatibility == 0.5);
    REQUIRE(report.phraseReportCount == 1);
    REQUIRE(report.chordReportCount == 2);
    CHECK(report.chordReports[0].soundingBeats == 1.0);
    CHECK(report.chordReports[1].soundingBeats == 1.0);
}

TEST_CASE("improv metrics retain silent target opportunities and measure sounding duration", "[improv][metrics]")
{
    const auto source = analysed("Cmaj7:2 G7:2");
    const auto empty = arpe::ImprovMetrics::analyse(nullptr, 0, source, window(4.0));

    CHECK(empty.harmonicTargetOpportunities == 1);
    CHECK(empty.harmonicTargetMisses == 1);
    CHECK(empty.silenceRatio == 1.0);
    REQUIRE(empty.firstFailure.valid);
    CHECK(empty.firstFailure.rule == arpe::ImprovFailureRule::MissedChordChangeTarget);
    CHECK(empty.firstFailure.ppq == 2.0);
    CHECK(empty.firstFailure.scoreContribution == 1.0);

    const std::array<arpe::MetricNote, 1> notes{{{0.0, 1.0, 60, 0, true, true}}};
    const auto sparse = arpe::ImprovMetrics::analyse(notes.data(), notes.size(), source, window(4.0));
    CHECK(sparse.soundingDurationBeats == 1.0);
    CHECK(sparse.silenceRatio == 0.75);
    CHECK(sparse.onsetsPerBar == 1.0);
    REQUIRE(sparse.phraseReportCount == 1);
    REQUIRE(sparse.chordReportCount == 2);
    CHECK(sparse.phraseReports[0].stableNotes == 1);
    CHECK(sparse.phraseReports[0].noteDensity == 4.0);
    CHECK(sparse.phraseReports[0].silenceRatio == 0.0);
    CHECK(sparse.chordReports[0].stableNotes == 1);
    CHECK(sparse.chordReports[0].noteDensity == 2.0);
    CHECK(sparse.chordReports[0].silenceRatio == 0.5);
}

TEST_CASE("improv metrics catch wrong targets, unresolved chromatic notes and key drift", "[improv][metrics]")
{
    const auto source = analysed("Cmaj7:4 G7:4 Cmaj7:4");
    const std::array<arpe::MetricNote, 4> notes{{
        {0.0, 1.0, 61, 0, true, false},
        {1.0, 1.0, 64, 0, true, false},
        {3.75, 0.5, 66, 0, true, false},
        {7.75, 0.5, 61, 0, true, true},
    }};
    const auto report = arpe::ImprovMetrics::analyse(notes.data(), notes.size(), source, window(12.0));

    CHECK(report.unresolvedChromatic >= 1);
    CHECK(report.resolvedChromatic == 0);
    CHECK(report.keyDriftNotes >= 2);
    CHECK(report.harmonicTargetOpportunities == 2);
    CHECK(report.harmonicTargetMisses >= 1);
    REQUIRE(report.firstFailure.valid);
    CHECK(report.firstFailure.rule == arpe::ImprovFailureRule::UnresolvedChromatic);
    CHECK(report.firstFailure.ppq == 0.0);
    CHECK(report.firstFailure.pitch == 61);
    CHECK(report.firstFailure.chordIndex == 0);
    CHECK(report.firstFailure.scoreContribution == 1.0);
    CHECK(std::string(arpe::ImprovMetrics::failureRuleName(report.firstFailure.rule)) == "unresolved-chromatic");
}

TEST_CASE("improv metrics score phrase endings against their harmony", "[improv][metrics]")
{
    const auto source = analysed("Cmaj7");
    const std::array<arpe::MetricNote, 2> notes{{
        {0.0, 1.0, 60, 0, true, false},
        {1.0, 1.0, 61, 0, true, true},
    }};
    const auto report = arpe::ImprovMetrics::analyse(notes.data(), notes.size(), source, window(4.0));

    CHECK(report.phraseEndings == 1);
    CHECK(report.stablePhraseEndings == 0);
    CHECK(report.phraseReports[0].phraseEndings == 1);
    CHECK(report.phraseReports[0].stablePhraseEndings == 0);
    REQUIRE(report.firstFailure.valid);
    CHECK(report.firstFailure.rule == arpe::ImprovFailureRule::UnstablePhraseEnding);
    CHECK(report.firstFailure.scoreContribution == 1.0);
}

TEST_CASE("improv metrics find repeated phrases and invalid timing", "[improv][metrics]")
{
    const auto source = analysed("Cmaj7");
    const std::array<arpe::MetricNote, 8> notes{{
        {0.0, 1.0, 60, 0, true, false},
        {1.0, 1.0, 64, 0, true, false},
        {2.0, 1.0, 67, 0, true, false},
        {3.0, 1.0, 72, 0, true, true},
        {4.0, 1.0, 60, 1, true, false},
        {5.0, 1.0, 64, 1, true, false},
        {6.0, 1.0, 67, 1, true, false},
        {7.0, 1.0, 72, 1, true, true},
    }};
    const auto report = arpe::ImprovMetrics::analyse(notes.data(), notes.size(), source, window(8.0));

    CHECK(report.repeatedPhrases == 1);
    REQUIRE(report.phraseReportCount == 2);
    CHECK(report.phraseReports[1].repeatedMaterial);
    CHECK(report.registerCoverage == 12);
    CHECK(report.onsetsPerBar == 4.0);
    CHECK(report.silenceRatio == 0.0);
    CHECK(report.meanMetricalStrength > 0.0);
    CHECK(report.meanMetricalStrength <= 1.0);

    auto invalidNotes = notes;
    invalidNotes[0].length = 0.0;
    const auto invalid = arpe::ImprovMetrics::analyse(invalidNotes.data(), invalidNotes.size(), source, window(8.0));
    CHECK(invalid.timingErrors == 1);
    REQUIRE(invalid.firstFailure.valid);
    CHECK(invalid.firstFailure.rule == arpe::ImprovFailureRule::InvalidTiming);
    CHECK(invalid.firstFailure.scoreContribution == 1.0);
}
