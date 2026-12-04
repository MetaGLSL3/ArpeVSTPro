#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <functional>
#include <memory>

#include "AllocationGuard.h"
#include "Plugin/PluginProcessor.h"
#include "PluginRig.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/PartLegend.h"
#include "Visual/ViewTransform.h"
#include "Visual/VisualScene.h"

namespace
{
namespace Ids = arpe::ParameterIds;
constexpr float kWidth = 1000.0f;
constexpr float kHeight = 480.0f;
constexpr double kPlayhead = 8.0;
constexpr float kLowPitch = 40.0f;
constexpr float kHighPitch = 96.0f;
constexpr float kTolerance = 1.0e-3f;
constexpr std::uint8_t kVelocity = 100;
constexpr std::uint8_t kLeadNote = 76;
constexpr std::uint8_t kAnswerNote = 79;
constexpr std::uint8_t kPlannedNote = 74;
constexpr std::uint8_t kMotif = 2;
constexpr int kPlannedNotes = 3;
constexpr int kBuildFrames = 200;
constexpr double kFrameBeats = 0.01;

arpe::ViewTransform viewAt(double playhead = kPlayhead)
{
    return {kWidth, kHeight, playhead, kLowPitch, kHighPitch};
}

arpe::NoteVisualEvent eventOf(double ppq, int note, std::uint8_t source, float length = 0.5f)
{
    return {ppq, length, static_cast<std::uint8_t>(note), kVelocity, source, 0};
}

std::uint8_t sourceOf(arpe::PartId part)
{
    return static_cast<std::uint8_t>(part);
}

bool sameColour(const arpe::Rgba& colour, juce::Colour expected)
{
    return colour.red == Catch::Approx(expected.getFloatRed()) &&
           colour.green == Catch::Approx(expected.getFloatGreen()) &&
           colour.blue == Catch::Approx(expected.getFloatBlue());
}

int countNodes(const arpe::VisualScene& scene, const std::function<bool(const arpe::NodeInstance&)>& match)
{
    int total = 0;
    for (const auto& command : scene.commands())
        if (command.kind == arpe::DrawKind::Nodes)
            for (int index = command.first; index < command.first + command.count; ++index)
                total += match(scene.nodes()[index]) ? 1 : 0;
    return total;
}

int countPaths(const arpe::VisualScene& scene, const std::function<bool(const arpe::DrawCommand&, const arpe::PathInstance&)>& match)
{
    int total = 0;
    for (const auto& command : scene.commands())
        if (command.kind == arpe::DrawKind::Paths)
            for (int index = command.first; index < command.first + command.count; ++index)
                total += match(command, scene.paths()[index]) ? 1 : 0;
    return total;
}

bool near(float actual, float expected)
{
    return std::abs(actual - expected) <= kTolerance;
}

arpe::ChordVoiceSnapshot snapshotWithPlan()
{
    arpe::ChordVoiceSnapshot snapshot{};
    snapshot.playing = true;
    snapshot.ppq = kPlayhead;
    snapshot.chordLength = 4.0f;
    snapshot.plannedCount = kPlannedNotes;
    snapshot.planned[0] = {kPlayhead + 1.0, 0.5f, kPlannedNote, 0, true};
    snapshot.planned[1] = {kPlayhead + 2.0, 0.5f, kPlannedNote, kMotif, false};
    snapshot.planned[2] = {kPlayhead - 1.0, 0.5f, kPlannedNote, 0, true};
    return snapshot;
}

void addBandEvents(arpe::VisualScene& scene)
{
    scene.addNote(eventOf(kPlayhead - 2.0, 36, sourceOf(arpe::PartId::Bass)));
    scene.addNote(eventOf(kPlayhead - 1.0, 43, sourceOf(arpe::PartId::Bass)));
    scene.addNote(eventOf(kPlayhead - 1.5, 60, sourceOf(arpe::PartId::Comp), 1.0f));
    scene.addNote(eventOf(kPlayhead - 1.5, 64, sourceOf(arpe::PartId::Comp), 1.0f));
    scene.addNote(eventOf(kPlayhead - 1.0, 36, sourceOf(arpe::PartId::Drums)));
    scene.addNote(eventOf(kPlayhead - 0.5, 42, sourceOf(arpe::PartId::Drums)));
    scene.addNote(eventOf(kPlayhead - 0.75, kLeadNote, arpe::kLeadVisualSource));
    scene.addNote(eventOf(kPlayhead - 0.25, kAnswerNote, sourceOf(arpe::PartId::Improv)));
}
}

TEST_CASE("the scene draws bass, comping, drums, leads, answers and the planned phrase for a fixed snapshot",
          "[visual][band]")
{
    auto scene = std::make_unique<arpe::VisualScene>();
    const auto view = viewAt();
    scene->follow(kPlayhead);
    addBandEvents(*scene);
    scene->build(snapshotWithPlan(), view, 1.0f);

    const auto bass = arpe::Palette::parts[arpe::indexOf(arpe::PartId::Bass)];
    const auto comp = arpe::Palette::parts[arpe::indexOf(arpe::PartId::Comp)];
    const auto drums = arpe::Palette::parts[arpe::indexOf(arpe::PartId::Drums)];

    SECTION("bass notes sit in the bass lane as nodes joined by a stepped line")
    {
        for (const int note : {36, 43})
            CHECK(countNodes(*scene, [&](const arpe::NodeInstance& node) {
                      return sameColour(node.colour, bass) && node.ring == 0.0f &&
                             near(node.y, scene->bassLaneY(note, view));
                  }) == 1);
        const int steps = countPaths(*scene, [&](const arpe::DrawCommand&, const arpe::PathInstance& path) {
            return sameColour(path.colour, bass) && (near(path.curve.start.y, scene->bassLaneY(36, view)) ||
                                                     near(path.curve.end.y, scene->bassLaneY(43, view)));
        });
        CHECK(steps == 2);
        const float drumLaneTop = scene->drumLaneBottom(view) - kHeight * arpe::VisualScene::kDrumLaneFraction;
        CHECK(scene->bassLaneY(36, view) < drumLaneTop);
        CHECK(scene->bassLaneY(43, view) >
              drumLaneTop - kHeight * (arpe::VisualScene::kBassLaneFraction + arpe::VisualScene::kDrumLaneFraction));
        CHECK(scene->bassLaneY(43, view) < scene->bassLaneY(36, view));
    }

    SECTION("comping chords become blocks on their own pitch rows")
    {
        for (const int note : {60, 64})
            CHECK(countPaths(*scene, [&](const arpe::DrawCommand& command, const arpe::PathInstance& path) {
                      return sameColour(path.colour, comp) &&
                             near(command.halfWidth, view.rowHeight() * 0.4f) &&
                             near(path.curve.start.y, view.y(static_cast<float>(note))) &&
                             near(path.curve.start.x, view.x(kPlayhead - 1.5)) &&
                             near(path.curve.end.x, view.x(kPlayhead - 0.5));
                  }) == 1);
    }

    SECTION("drum hits are vertical ticks rising from the bottom lane")
    {
        const int ticks = countPaths(*scene, [&](const arpe::DrawCommand&, const arpe::PathInstance& path) {
            return sameColour(path.colour, drums) && near(path.curve.start.y, scene->drumLaneBottom(view)) &&
                   near(path.curve.start.x, path.curve.end.x) && path.curve.end.y < path.curve.start.y &&
                   path.curve.end.y >= scene->drumLaneBottom(view) - kHeight * arpe::VisualScene::kDrumLaneFraction;
        });
        CHECK(ticks == 2);
    }

    SECTION("the player's lead note is white and its answer is linked by a dashed arc")
    {
        const auto white = juce::Colours::white;
        CHECK(countNodes(*scene, [&](const arpe::NodeInstance& node) {
                  return sameColour(node.colour, white) && node.colour.alpha == 1.0f &&
                         near(node.x, view.x(kPlayhead - 0.75)) && near(node.y, view.y(kLeadNote));
              }) == 1);
        const int links = countPaths(*scene, [&](const arpe::DrawCommand& command, const arpe::PathInstance& path) {
            return command.dash > 0.0f && sameColour(path.colour, white) &&
                   near(path.curve.start.x, view.x(kPlayhead - 0.75)) &&
                   near(path.curve.end.x, view.x(kPlayhead - 0.25)) && near(path.curve.end.y, view.y(kAnswerNote));
        });
        CHECK(links == 1);
    }

    SECTION("the planned phrase is dimmed ahead of the playhead with rings on targets and motifs")
    {
        const auto magenta = arpe::Palette::improvMagenta;
        const int bars = countPaths(*scene, [&](const arpe::DrawCommand&, const arpe::PathInstance& path) {
            return sameColour(path.colour, magenta) && path.colour.alpha < 1.0f &&
                   near(path.curve.start.y, view.y(kPlannedNote)) && path.curve.start.x > view.playheadX();
        });
        CHECK(bars == 2);
        CHECK(countPaths(*scene, [&](const arpe::DrawCommand&, const arpe::PathInstance& path) {
                  return near(path.curve.start.x, view.x(kPlayhead - 1.0)) &&
                         near(path.curve.start.y, view.y(kPlannedNote));
              }) == 0);
        CHECK(countNodes(*scene, [&](const arpe::NodeInstance& node) {
                  return node.ring > 0.0f && sameColour(node.colour, magenta) &&
                         near(node.x, view.x(kPlayhead + 1.0));
              }) == 1);
        CHECK(countNodes(*scene, [&](const arpe::NodeInstance& node) {
                  return node.ring > 0.0f && !sameColour(node.colour, magenta) &&
                         near(node.x, view.x(kPlayhead + 2.0));
              }) == 1);
    }
}

TEST_CASE("a lead without an answer within the window draws no link", "[visual][band]")
{
    auto scene = std::make_unique<arpe::VisualScene>();
    scene->follow(kPlayhead);
    scene->addNote(eventOf(kPlayhead - 3.0, kLeadNote, arpe::kLeadVisualSource));
    scene->addNote(eventOf(kPlayhead - 2.0, kLeadNote, sourceOf(arpe::PartId::Arp)));
    scene->build(snapshotWithPlan(), viewAt(), 1.0f);
    CHECK(countPaths(*scene, [](const arpe::DrawCommand& command, const arpe::PathInstance&) {
              return command.dash > 0.0f;
          }) == 0);
}

TEST_CASE("motifs developed from the same source share one outline hue", "[visual][band]")
{
    auto scene = std::make_unique<arpe::VisualScene>();
    auto snapshot = snapshotWithPlan();
    snapshot.planned[0] = {kPlayhead + 1.0, 0.5f, kPlannedNote, kMotif, false};
    snapshot.planned[1] = {kPlayhead + 3.0, 0.5f, kPlannedNote + 2, kMotif, false};
    scene->follow(kPlayhead);
    const auto view = viewAt();
    scene->build(snapshot, view, 1.0f);

    const arpe::NodeInstance* first = nullptr;
    const arpe::NodeInstance* second = nullptr;
    for (const auto& command : scene->commands())
        if (command.kind == arpe::DrawKind::Nodes)
            for (int index = command.first; index < command.first + command.count; ++index)
            {
                const auto& node = scene->nodes()[index];
                if (node.ring > 0.0f && near(node.x, view.x(kPlayhead + 1.0)))
                    first = &node;
                if (node.ring > 0.0f && near(node.x, view.x(kPlayhead + 3.0)))
                    second = &node;
            }
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK(first->colour.red == second->colour.red);
    CHECK(first->colour.green == second->colour.green);
    CHECK(first->colour.blue == second->colour.blue);
}

TEST_CASE("building the band scene never allocates", "[visual][band][realtime]")
{
    auto scene = std::make_unique<arpe::VisualScene>();
    const auto snapshot = snapshotWithPlan();
    std::size_t allocations = 0;
    arpe::testing::AllocationGuard::resetCount();
    {
        const arpe::testing::AllocationGuard guard;
        for (int frame = 0; frame < kBuildFrames; ++frame)
        {
            const double ppq = scene->follow(kPlayhead + frame * kFrameBeats);
            for (const auto source : {sourceOf(arpe::PartId::Bass), sourceOf(arpe::PartId::Comp),
                                      sourceOf(arpe::PartId::Drums), sourceOf(arpe::PartId::Improv),
                                      arpe::kLeadVisualSource})
                scene->addNote(eventOf(ppq, 48 + source, source));
            scene->build(snapshot, viewAt(ppq), 1.0f);
        }
        allocations = arpe::testing::AllocationGuard::allocations();
    }
    CHECK(allocations == 0);
}

TEST_CASE("the legend names every part and its internal instrument or MIDI channel", "[visual][legend]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    auto entries = arpe::PartLegend::describe(*rig.processor);
    const std::array<const char*, arpe::kPartCount> names{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
    for (std::size_t index = 0; index < entries.size(); ++index)
    {
        CHECK(entries[index].part == names[index]);
        CHECK(entries[index].instrument.isNotEmpty());
        CHECK_FALSE(entries[index].instrument.startsWith("MIDI ch"));
    }

    rig.set(Ids::synthOn, 0.0f);
    entries = arpe::PartLegend::describe(*rig.processor);
    for (const auto& entry : entries)
        CHECK(entry.instrument.startsWith("MIDI ch"));

    arpe::MetalLookAndFeel theme;
    arpe::PartLegend legend{theme};
    legend.update(entries);
    CHECK((legend.entries() == entries));
}

TEST_CASE("mixer meters read the internal instrument levels from atomics", "[visual][meter]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    rig.onlyPart(Ids::voicesOn);
    rig.runSeconds(1.0);
    CHECK(rig.processor->takePartLevel(arpe::PartId::Voices) > 0.0f);
    CHECK(rig.processor->takePartLevel(arpe::PartId::Voices) == 0.0f);
    CHECK(rig.processor->takePartLevel(arpe::PartId::Drums) == 0.0f);

    float source = 0.5f;
    arpe::LevelMeter meter{juce::Colours::orange, [&source] { return source; }};
    meter.poll();
    CHECK(meter.level() == Catch::Approx(0.5f));
    source = 0.0f;
    meter.poll();
    CHECK(meter.level() == Catch::Approx(0.5f * arpe::LevelMeter::kDecayPerFrame));
    source = 0.9f;
    meter.poll();
    CHECK(meter.level() == Catch::Approx(0.9f));
}
