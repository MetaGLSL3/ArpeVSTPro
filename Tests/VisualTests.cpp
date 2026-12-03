#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <memory>
#include <string_view>

#include "Core/Harmony/PathPlanner.h"
#include "Core/Performance/NoteTracker.h"
#include "Core/Theory/ChordParser.h"
#include "Ui/KeyboardRuler.h"
#include "Visual/PathGeometry.h"
#include "Visual/ViewTransform.h"
#include "Visual/VisualCanvas.h"
#include "Visual/VisualScene.h"

namespace
{
constexpr float kWidth = 1000.0f;
constexpr float kHeight = 480.0f;
constexpr double kPlayhead = 10.0;
constexpr float kLowPitch = 46.0f;
constexpr float kHighPitch = 98.0f;
constexpr float kTolerance = 1.0e-3f;

arpe::ViewTransform standardView(double playhead = kPlayhead)
{
    return {kWidth, kHeight, playhead, kLowPitch, kHighPitch};
}

arpe::Chord chordOf(std::string_view text)
{
    const auto slot = arpe::ChordParser::parseChordSlot(text);
    REQUIRE(slot.has_value());
    return slot->chord;
}

arpe::VoiceState voiceStateOf(const arpe::VoicePath& path, int currentNote)
{
    arpe::VoiceState state{};
    state.currentNote = static_cast<std::uint8_t>(currentNote);
    state.sourceNote = path.from;
    state.targetNote = path.to;
    state.resolvedStyle = static_cast<std::uint8_t>(path.resolvedStyle);
    state.waypointCount = static_cast<std::uint8_t>(path.points.size());
    for (std::size_t index = 0; index < path.points.size(); ++index)
        state.waypoints[index] = {path.points[index].beat, path.points[index].note, path.points[index].flags};
    return state;
}

void checkPoint(arpe::ViewPoint actual, arpe::ViewPoint expected)
{
    CHECK(actual.x == Catch::Approx(expected.x).margin(kTolerance));
    CHECK(actual.y == Catch::Approx(expected.y).margin(kTolerance));
}
}

TEST_CASE("view transform places the playhead at 35 percent with 4 beats behind and 8 ahead", "[visual]")
{
    const auto view = standardView();
    CHECK(view.playheadX() == Catch::Approx(kWidth * 0.35f));
    CHECK(view.x(kPlayhead) == Catch::Approx(view.playheadX()));
    CHECK(view.x(kPlayhead + arpe::ViewTransform::kBeatsAhead) <= Catch::Approx(kWidth));
    CHECK(view.x(kPlayhead - arpe::ViewTransform::kBeatsBehind) >= Catch::Approx(0.0f).margin(kTolerance));
    CHECK(view.firstVisiblePpq() <= kPlayhead - arpe::ViewTransform::kBeatsBehind);
    CHECK(view.lastVisiblePpq() >= kPlayhead + arpe::ViewTransform::kBeatsAhead - kTolerance);
    CHECK(view.x(kPlayhead + 1.0) - view.x(kPlayhead) == Catch::Approx(view.pixelsPerBeat()));
}

TEST_CASE("view transform maps pitch rows like the keyboard ruler", "[visual]")
{
    const auto view = standardView();
    const arpe::PitchAxis axis{static_cast<int>(kLowPitch), static_cast<int>(kHighPitch)};
    const float row = axis.rowHeight(kHeight);

    CHECK(view.rowHeight() == Catch::Approx(row));
    for (int note = axis.low; note <= axis.high; ++note)
        CHECK(view.y(static_cast<float>(note)) ==
              Catch::Approx(axis.noteTop(note, kHeight) + row * 0.5f).margin(kTolerance));
    CHECK(view.y(kHighPitch) < view.y(kLowPitch));
}

TEST_CASE("pitch range is smoothed over 150 ms", "[visual]")
{
    arpe::PitchRangeSmoother smoother;
    smoother.setTarget(kLowPitch, kHighPitch);
    smoother.advance(0.0);
    CHECK(smoother.low() == kLowPitch);
    CHECK(smoother.high() == kHighPitch);

    smoother.setTarget(40.0f, 100.0f);
    smoother.advance(arpe::PitchRangeSmoother::kDurationSeconds / 2.0);
    CHECK(smoother.low() == Catch::Approx(43.0f));
    CHECK(smoother.high() == Catch::Approx(99.0f));

    smoother.advance(arpe::PitchRangeSmoother::kDurationSeconds / 2.0);
    CHECK(smoother.low() == 40.0f);
    CHECK(smoother.high() == 100.0f);
}

TEST_CASE("segment control points follow the P1 and P2 rule", "[visual]")
{
    const arpe::ViewPoint start{10.0f, 20.0f};
    const arpe::ViewPoint end{110.0f, 80.0f};
    const auto curve = arpe::PathGeometry::segment(start, end);

    checkPoint(curve.start, start);
    checkPoint(curve.startControl, {60.0f, 20.0f});
    checkPoint(curve.endControl, {60.0f, 80.0f});
    checkPoint(curve.end, end);
    checkPoint(arpe::PathGeometry::evaluate(curve, 0.0f), start);
    checkPoint(arpe::PathGeometry::evaluate(curve, 1.0f), end);
    checkPoint(arpe::PathGeometry::evaluate(curve, 0.5f), {60.0f, 50.0f});
}

TEST_CASE("each planned voice path ends on its target note at the chord change", "[visual]")
{
    constexpr double chordStart = 8.0;
    constexpr float chordLength = 4.0f;
    constexpr double playhead = chordStart + 0.5;
    const auto view = standardView(playhead);

    struct Case
    {
        int from;
        int to;
        arpe::PathStyle style;
    };

    const std::array cases{Case{67, 72, arpe::PathStyle::ScaleWalk}, Case{60, 64, arpe::PathStyle::Chromatic},
                           Case{65, 64, arpe::PathStyle::Approach},  Case{62, 64, arpe::PathStyle::Enclosure},
                           Case{55, 55, arpe::PathStyle::Direct},    Case{59, 72, arpe::PathStyle::Auto},
                           Case{71, 72, arpe::PathStyle::Suspension}};

    for (const auto& item : cases)
    {
        const arpe::PathRequest request{item.from, item.to,     chordOf("G7"), chordOf("Cmaj7"),
                                        chordLength, 4.0f,       0.25f,         0.25f,
                                        item.style};
        const auto path = arpe::PathPlanner::plan(request);
        const auto state = voiceStateOf(path, item.from);

        arpe::VoiceSegments segments;
        arpe::PathGeometry::plannedVoicePath(state, chordStart, view, segments);
        REQUIRE(segments.size() > 0);

        checkPoint(segments[0].start, view.point(playhead, static_cast<float>(item.from)));
        for (std::size_t index = 1; index < segments.size(); ++index)
            checkPoint(segments[index].start, segments[index - 1].end);
        for (const auto& curve : segments)
        {
            CHECK(curve.startControl.y == curve.start.y);
            CHECK(curve.endControl.y == curve.end.y);
            CHECK(curve.startControl.x == Catch::Approx((curve.start.x + curve.end.x) * 0.5f));
        }

        const auto& last = segments[segments.size() - 1];
        CHECK(last.end.y == Catch::Approx(view.y(static_cast<float>(item.to))));
        if (path.resolvedStyle == arpe::PathStyle::Suspension)
            CHECK(last.end.x > view.x(chordStart + chordLength));
        else
            CHECK(last.end.x == Catch::Approx(view.x(chordStart + chordLength)));
    }
}

TEST_CASE("path vertex buffer holds 65 parameter pairs per side", "[visual]")
{
    const auto parameters = arpe::VisualCanvas::pathParameters();
    REQUIRE(parameters.size() == 65u * 2u * 2u);
    CHECK(parameters[0] == 0.0f);
    CHECK(parameters[1] == -1.0f);
    CHECK(parameters[2] == 0.0f);
    CHECK(parameters[3] == 1.0f);
    CHECK(parameters[parameters.size() - 2] == 1.0f);
    CHECK(parameters[parameters.size() - 1] == 1.0f);
}

TEST_CASE("visual histories keep a fixed capacity and reset on a backward jump", "[visual]")
{
    auto scene = std::make_unique<arpe::VisualScene>();
    arpe::ChordVoiceSnapshot snapshot{};
    snapshot.voiceCount = 3;
    snapshot.chordLength = 4.0f;
    snapshot.playing = true;

    for (int frame = 0; frame < 4000; ++frame)
    {
        const double ppq = scene->follow(frame * 0.01);
        snapshot.ppq = ppq;
        snapshot.beatInChord = ppq - static_cast<double>(static_cast<int>(ppq / 4.0) * 4);
        for (int voice = 0; voice < 3; ++voice)
            snapshot.voices[static_cast<std::size_t>(voice)].currentNote = static_cast<std::uint8_t>(60 + voice + frame % 2);
        scene->addNote({ppq, 0.25f, 72, 100, static_cast<std::uint8_t>(arpe::NoteSource::Improvisation), 0});
        scene->build(snapshot, standardView(ppq), 1.0f);
    }

    CHECK(scene->trailSize(0) == arpe::VisualScene::kTrailCapacity);
    CHECK(scene->glowSize() == arpe::VisualScene::kGlowCapacity);
    CHECK(scene->commands().size() > 0);
    for (const auto& command : scene->commands())
        CHECK(command.count <= (command.kind == arpe::DrawKind::Paths ? arpe::VisualScene::kPathCapacity
                                                                      : arpe::VisualScene::kNodeCapacity));

    CHECK(scene->follow(1.0) == 1.0);
    CHECK(scene->trailSize(0) == 0);
    CHECK(scene->glowSize() == 0);
}

TEST_CASE("playhead never moves backwards within the jump tolerance", "[visual]")
{
    auto scene = std::make_unique<arpe::VisualScene>();
    CHECK(scene->follow(4.0) == 4.0);
    CHECK(scene->follow(3.9) == 4.0);
    CHECK(scene->follow(4.2) == 4.2);
}
