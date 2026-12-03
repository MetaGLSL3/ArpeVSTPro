#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "Core/Harmony/PathPlanner.h"
#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Random.h"
#include "Core/Theory/ChordParser.h"

namespace
{
arpe::Chord chordOf(std::string_view text)
{
    const auto slot = arpe::ChordParser::parseChordSlot(text);
    REQUIRE(slot.has_value());
    return slot->chord;
}

arpe::Progression progressionOf(std::string_view text)
{
    const auto result = arpe::ChordParser::parseProgression(text);
    REQUIRE_FALSE(result.error.has_value());
    return result.progression;
}

arpe::PathRequest requestOf(int from, int to, arpe::PathStyle style, std::string_view current = "Cmaj7",
                            std::string_view next = "Cmaj7", float length = 4.0f, float span = 0.25f,
                            float step = 0.25f)
{
    return {from, to, chordOf(current), chordOf(next), length, 4.0f, span, step, style};
}

struct PlainWaypoint
{
    float beat;
    int note;
    int flags;

    friend bool operator==(const PlainWaypoint&, const PlainWaypoint&) = default;
};

std::vector<PlainWaypoint> plainPoints(const arpe::VoicePath& path)
{
    std::vector<PlainWaypoint> points;
    for (const auto& point : path.points)
        points.push_back({point.beat, point.note, point.flags});
    return points;
}

std::vector<std::vector<PlainWaypoint>> plainPaths(const arpe::ProgressionPlayer& player)
{
    std::vector<std::vector<PlainWaypoint>> paths;
    for (const auto& path : player.paths())
        paths.push_back(plainPoints(path));
    return paths;
}

std::vector<int> notesOf(const arpe::Voicing& voicing)
{
    return {voicing.begin(), voicing.end()};
}

void runBlocks(arpe::ProgressionPlayer& player, double fromPpq, double toPpq, double blockBeats)
{
    for (double ppq = fromPpq; ppq < toPpq; ppq += blockBeats)
        player.update(ppq);
}
}

TEST_CASE("every style keeps waypoints sorted and in range", "[paths]")
{
    arpe::Random random{99};
    const float lengths[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 8.0f};
    const float spans[] = {0.125f, 0.25f, 0.5f, 1.0f};
    const float steps[] = {0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f};
    int violations = 0;

    for (int trial = 0; trial < 20000; ++trial)
    {
        const arpe::Chord current{static_cast<std::uint8_t>(random.nextInt(12)), 0,
                                  static_cast<arpe::ChordQuality>(random.nextInt(arpe::kChordQualityCount))};
        const arpe::Chord next{static_cast<std::uint8_t>(random.nextInt(12)), 0,
                               static_cast<arpe::ChordQuality>(random.nextInt(arpe::kChordQualityCount))};
        const float length = lengths[random.nextInt(6)];
        const float nextLength = lengths[random.nextInt(6)];
        const auto style = static_cast<arpe::PathStyle>(random.nextInt(arpe::kPathStyleCount));
        const int from = random.nextInt(128);
        const int to = random.nextInt(4) == 0 ? random.nextInt(128)
                                              : std::clamp(from + random.nextInt(25) - 12, 0, 127);
        const arpe::PathRequest request{from, to, current, next, length, nextLength, spans[random.nextInt(4)],
                                        steps[random.nextInt(7)], style};
        const auto path = arpe::PathPlanner::plan(request);

        bool valid = path.points.size() >= 2 && path.points[0].beat == 0.0f && path.points[0].note == from &&
                     path.points[path.points.size() - 1].note == to &&
                     path.resolvedStyle != arpe::PathStyle::Auto;
        float previousBeat = 0.0f;
        for (const auto& point : path.points)
        {
            valid = valid && point.beat >= previousBeat && point.beat >= 0.0f &&
                    point.beat <= length + nextLength / 2.0f && point.note <= 127;
            previousBeat = point.beat;
        }

        if (!valid)
        {
            ++violations;
            UNSCOPED_INFO("trial " << trial << " from " << from << " to " << to << " style "
                                   << static_cast<int>(style));
        }
    }

    CHECK(violations == 0);
}

TEST_CASE("scale walk from G4 to C5 over Cmaj7", "[paths]")
{
    const auto path = arpe::PathPlanner::plan(requestOf(67, 72, arpe::PathStyle::ScaleWalk));

    CHECK(path.resolvedStyle == arpe::PathStyle::ScaleWalk);
    CHECK(plainPoints(path) == std::vector<PlainWaypoint>{{0.0f, 67, 0},
                                                           {3.5f, 69, arpe::kWaypointPassing},
                                                           {3.75f, 71, arpe::kWaypointPassing},
                                                           {4.0f, 72, arpe::kWaypointTarget}});
}

TEST_CASE("scale walk is subsampled evenly and ends one step before the change", "[paths]")
{
    const auto path = arpe::PathPlanner::plan(requestOf(48, 72, arpe::PathStyle::ScaleWalk, "C", "C", 4.0f, 0.5f, 0.5f));

    REQUIRE(path.points.size() == 2 + 4);
    CHECK(path.points[1].beat == 2.0f);
    CHECK(path.points[4].beat == 3.5f);
    CHECK(path.points[4].note == 71);
}

TEST_CASE("chromatic walk uses every semitone", "[paths]")
{
    const auto path = arpe::PathPlanner::plan(requestOf(64, 60, arpe::PathStyle::Chromatic));

    CHECK(plainPoints(path) == std::vector<PlainWaypoint>{{0.0f, 64, 0},
                                                           {3.25f, 63, arpe::kWaypointPassing},
                                                           {3.5f, 62, arpe::kWaypointPassing},
                                                           {3.75f, 61, arpe::kWaypointPassing},
                                                           {4.0f, 60, arpe::kWaypointTarget}});
}

TEST_CASE("enclosure towards 64 over C Ionian", "[paths]")
{
    const auto path = arpe::PathPlanner::plan(requestOf(55, 64, arpe::PathStyle::Enclosure, "C", "C"));

    CHECK(plainPoints(path) == std::vector<PlainWaypoint>{{0.0f, 55, 0},
                                                           {3.5f, 65, arpe::kWaypointApproach},
                                                           {3.75f, 63, arpe::kWaypointApproach},
                                                           {4.0f, 64, arpe::kWaypointTarget}});
}

TEST_CASE("approach comes from below when rising and from above when falling", "[paths]")
{
    CHECK(arpe::PathPlanner::plan(requestOf(60, 64, arpe::PathStyle::Approach)).points[1].note == 63);
    CHECK(arpe::PathPlanner::plan(requestOf(64, 64, arpe::PathStyle::Approach)).points[1].note == 63);
    CHECK(arpe::PathPlanner::plan(requestOf(67, 64, arpe::PathStyle::Approach)).points[1].note == 65);
    CHECK(arpe::PathPlanner::plan(requestOf(67, 64, arpe::PathStyle::Approach)).points[1].beat == 3.75f);
}

TEST_CASE("suspension holds the source into the next chord", "[paths]")
{
    auto request = requestOf(65, 64, arpe::PathStyle::Suspension, "G7", "C");
    request.nextLength = 1.0f;
    const auto shortNext = arpe::PathPlanner::plan(request);
    request.nextLength = 8.0f;
    const auto longNext = arpe::PathPlanner::plan(request);

    CHECK(plainPoints(shortNext) == std::vector<PlainWaypoint>{{0.0f, 65, 0},
                                                                {4.0f, 65, arpe::kWaypointSuspended},
                                                                {4.5f, 64, arpe::kWaypointTarget}});
    CHECK(longNext.points[2].beat == 5.0f);
}

TEST_CASE("auto style follows distance and role", "[paths]")
{
    using arpe::PathStyle;
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(64, 64, PathStyle::Auto)) == PathStyle::Direct);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(65, 64, PathStyle::Auto, "G7", "C")) == PathStyle::Suspension);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(62, 60, PathStyle::Auto, "G7", "C")) == PathStyle::Approach);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(67, 72, PathStyle::Auto)) == PathStyle::ScaleWalk);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(64, 69, PathStyle::Auto)) == PathStyle::ScaleWalk);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(60, 66, PathStyle::Auto)) == PathStyle::Enclosure);
}

TEST_CASE("short windows fall back to simpler styles", "[paths]")
{
    using arpe::PathStyle;
    CHECK(arpe::PathPlanner::maximumPathNotes(requestOf(60, 72, PathStyle::ScaleWalk, "C", "C", 4.0f, 1.0f, 0.125f)) ==
          14);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(60, 72, PathStyle::ScaleWalk, "C", "C", 1.0f, 0.125f, 0.25f)) ==
          PathStyle::Direct);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(60, 72, PathStyle::Enclosure, "C", "C", 1.0f, 0.25f, 0.25f)) ==
          PathStyle::Approach);
    CHECK(arpe::PathPlanner::resolveStyle(requestOf(60, 72, PathStyle::Enclosure, "C", "C", 2.0f, 0.25f, 0.25f)) ==
          PathStyle::Enclosure);
}

TEST_CASE("progression positions wrap in both directions", "[progression]")
{
    auto player = std::make_unique<arpe::ProgressionPlayer>();
    player->setProgression(progressionOf("Dm7 G7:2 Cmaj7:6"));

    const auto inside = player->locate(5.5);
    CHECK(inside.chordIndex == 1);
    CHECK(inside.beatInChord == 1.5);
    CHECK(inside.cycle == 0);

    const auto later = player->locate(12.0 * 3 + 7.0);
    CHECK(later.chordIndex == 2);
    CHECK(later.beatInChord == 1.0);
    CHECK(later.cycle == 3);
    CHECK(later.chordStart == 42.0);

    const auto countIn = player->locate(-1.0);
    CHECK(countIn.chordIndex == 2);
    CHECK(countIn.beatInChord == 5.0);
    CHECK(countIn.cycle == -1);
}

TEST_CASE("voicing chain is built one chord per block and loops back", "[progression]")
{
    auto player = std::make_unique<arpe::ProgressionPlayer>();
    player->setProgression(progressionOf("Dm7 G7 Cmaj7 A7b9"));

    player->update(0.0);
    CHECK(player->chainLength() == 1);
    CHECK(player->currentVoicing().size() == 4);
    CHECK(notesOf(player->nextVoicing()) == notesOf(player->currentVoicing()));

    player->update(0.1);
    CHECK(player->chainLength() == 2);
    const auto firstVoicing = notesOf(player->currentVoicing());
    CHECK(notesOf(player->nextVoicing()) != firstVoicing);

    runBlocks(*player, 0.2, 12.5, 0.1);
    CHECK(player->chainLength() == 4);
    CHECK(player->position().chordIndex == 3);

    std::vector<int> targets;
    for (std::size_t voice = 0; voice < 4; ++voice)
        targets.push_back(player->paths()[voice].to);
    CHECK(targets == firstVoicing);
}

TEST_CASE("current voicing is held until the chain reaches it", "[progression]")
{
    auto player = std::make_unique<arpe::ProgressionPlayer>();
    player->setProgression(progressionOf("Dm7 G7 Cmaj7 A7b9"));
    runBlocks(*player, 0.0, 4.0, 0.5);
    const auto heldDuringDm7 = notesOf(player->currentVoicing());

    player->setProgression(progressionOf("Dm7 G7 Cmaj7 A7b9"));
    player->update(8.0);
    CHECK(player->chainLength() == 1);
    CHECK(player->position().chordIndex == 2);
    CHECK(notesOf(player->currentVoicing()) == heldDuringDm7);

    player->update(8.1);
    player->update(8.2);
    CHECK(player->chainLength() == 3);
    CHECK(notesOf(player->currentVoicing()) != heldDuringDm7);
}

TEST_CASE("looped progression replays identical paths every cycle", "[progression]")
{
    for (const auto mode : {arpe::LeadingMode::Proximity, arpe::LeadingMode::ResolutionRules,
                            arpe::LeadingMode::Probabilistic})
    {
        auto player = std::make_unique<arpe::ProgressionPlayer>();
        arpe::VoicingSettings voicing;
        voicing.voiceCount = 5;
        voicing.mode = mode;
        voicing.temperature = 4.0f;
        voicing.seed = 1234;
        player->setVoicingSettings(voicing);

        arpe::PathSettings pathSettings;
        pathSettings.span = 0.5f;
        pathSettings.styles = {arpe::PathStyle::Auto,      arpe::PathStyle::ScaleWalk, arpe::PathStyle::Chromatic,
                               arpe::PathStyle::Enclosure, arpe::PathStyle::Approach,  arpe::PathStyle::Auto,
                               arpe::PathStyle::Auto,      arpe::PathStyle::Auto};
        player->setPathSettings(pathSettings);
        player->setProgression(progressionOf("Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8"));

        std::vector<std::vector<std::vector<PlainWaypoint>>> cycles(4);
        for (int cycle = 0; cycle < 4; ++cycle)
        {
            for (int chord = 0; chord < 7; ++chord)
            {
                const double chordEnd = cycle * 32.0 + (chord + 1) * 4.0 - 0.05;
                runBlocks(*player, chordEnd - 3.9, chordEnd, 0.1);
                for (const auto& path : plainPaths(*player))
                    cycles[static_cast<std::size_t>(cycle)].push_back(path);
            }
        }

        INFO("mode " << static_cast<int>(mode));
        CHECK(cycles[1] == cycles[0]);
        CHECK(cycles[2] == cycles[0]);
        CHECK(cycles[3] == cycles[0]);
    }
}

TEST_CASE("live chords wait for the quantisation boundary", "[progression][live]")
{
    auto player = std::make_unique<arpe::ProgressionPlayer>();
    player->setChordSource(arpe::ChordSource::LiveMidi);
    player->setLiveQuantize(arpe::LiveQuantize::Bar);

    player->update(0.0);
    CHECK_FALSE(player->hasChord());

    player->receiveLiveChord(chordOf("Dm7"), 0.5);
    player->update(0.5);
    REQUIRE(player->hasChord());
    CHECK(player->currentChord() == chordOf("Dm7"));
    CHECK(player->nextChord() == chordOf("Dm7"));

    player->receiveLiveChord(chordOf("G7"), 1.3);
    player->update(1.3);
    CHECK(player->currentChord() == chordOf("Dm7"));
    CHECK(player->nextChord() == chordOf("G7"));
    CHECK(player->hasPendingChord());
    CHECK(player->paths()[0].to == player->nextVoicing()[0]);

    player->update(3.9);
    CHECK(player->currentChord() == chordOf("Dm7"));

    player->update(4.0);
    CHECK(player->currentChord() == chordOf("G7"));
    CHECK(player->nextChord() == chordOf("G7"));
    CHECK_FALSE(player->hasPendingChord());
    CHECK(player->position().chordStart == 4.0);
}

TEST_CASE("live quantisation values", "[progression][live]")
{
    const struct
    {
        arpe::LiveQuantize quantize;
        double expectedStart;
    } cases[] = {{arpe::LiveQuantize::Off, 5.3}, {arpe::LiveQuantize::Quarter, 6.0},
                 {arpe::LiveQuantize::Half, 6.0}, {arpe::LiveQuantize::Bar, 8.0}};

    for (const auto& testCase : cases)
    {
        auto player = std::make_unique<arpe::ProgressionPlayer>();
        player->setChordSource(arpe::ChordSource::LiveMidi);
        player->setLiveQuantize(testCase.quantize);
        player->receiveLiveChord(chordOf("C"), 0.0);
        player->update(0.0);
        player->receiveLiveChord(chordOf("F"), 5.3);

        for (double ppq = 5.3; ppq < 9.0; ppq += 0.1)
        {
            player->update(ppq);
            if (player->currentChord() == chordOf("F"))
                break;
        }

        INFO("quantize " << static_cast<int>(testCase.quantize));
        CHECK(player->currentChord() == chordOf("F"));
        CHECK(player->position().chordStart == testCase.expectedStart);
    }
}

TEST_CASE("returning to the current live chord cancels the pending one", "[progression][live]")
{
    auto player = std::make_unique<arpe::ProgressionPlayer>();
    player->setChordSource(arpe::ChordSource::LiveMidi);
    player->receiveLiveChord(chordOf("C"), 0.0);
    player->update(0.0);
    player->receiveLiveChord(chordOf("F"), 0.5);
    player->receiveLiveChord(chordOf("C"), 0.6);
    player->update(1.0);

    CHECK_FALSE(player->hasPendingChord());
    CHECK(player->currentChord() == chordOf("C"));
    CHECK(player->nextChord() == chordOf("C"));
}
