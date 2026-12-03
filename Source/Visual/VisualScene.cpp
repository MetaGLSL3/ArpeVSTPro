#include "Visual/VisualScene.h"

#include <algorithm>
#include <cmath>

#include "Core/Performance/NoteTracker.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr float kNoDash = 0.0f;
constexpr float kDashed = 1.0f;
constexpr float kUnusedWidth = 0.0f;
constexpr float kOpaque = 1.0f;
constexpr float kUnitScale = 1.0f;
constexpr float kDiscShape = 0.0f;
constexpr float kRingShape = 1.0f;

constexpr double kTrailTransitionBeats = 0.25;
constexpr double kTrailFadeBeats = 4.5;
constexpr float kTrailAlpha = 0.75f;
constexpr float kTrailHalfWidth = 6.0f;

constexpr float kPlannedAlpha = 0.9f;
constexpr float kPlannedHalfWidth = 8.0f;

constexpr float kChordNodeRadius = 5.0f;
constexpr float kTargetRingRadius = 8.0f;
constexpr float kTargetPulseDepth = 0.15f;
constexpr float kFullTurn = 6.2831853f;

constexpr float kArcHalfWidth = 3.5f;
constexpr float kArcAlpha = 0.6f;
constexpr float kArcLiftRows = 1.2f;
constexpr double kArcMaximumGapBeats = 2.0;
constexpr float kArpNodeRadius = 3.5f;

constexpr float kTailHalfWidth = 7.0f;
constexpr std::array<float, VisualScene::kCometSlices> kTailAlphas{0.55f, 0.35f, 0.2f, 0.1f};
constexpr float kCometMinimumRadius = 3.0f;
constexpr float kCometVelocityRadius = 3.0f;
constexpr double kMinimumTailBeats = 0.125;

constexpr float kPlayheadHalfWidth = 5.0f;
constexpr float kPlayheadAlpha = 0.9f;

constexpr double kGlowBeats = 1.0;
constexpr float kGlowRadius = 6.0f;
constexpr float kGlowGrowth = 1.5f;
constexpr float kGlowAlpha = 0.8f;
constexpr float kMaximumVelocity = 127.0f;
constexpr double kNoteMarginBeats = 1.0;

Rgba rgba(juce::Colour colour, float alpha) noexcept
{
    return {colour.getFloatRed(), colour.getFloatGreen(), colour.getFloatBlue(), alpha};
}

juce::Colour sourceColour(const NoteVisualEvent& event) noexcept
{
    if (event.source == static_cast<std::uint8_t>(NoteSource::Arpeggio))
        return Palette::arpCyan;
    if (event.source == static_cast<std::uint8_t>(NoteSource::Improvisation))
        return Palette::improvMagenta;
    return Palette::voices[static_cast<std::size_t>(event.voice % kMaxVoices)];
}

float velocityAmount(const NoteVisualEvent& event) noexcept
{
    return static_cast<float>(event.velocity) / kMaximumVelocity;
}

float fadeWithAge(double age, double span) noexcept
{
    return static_cast<float>(std::clamp(1.0 - age / span, 0.0, 1.0));
}

bool isSource(const NoteVisualEvent& event, NoteSource source) noexcept
{
    return event.source == static_cast<std::uint8_t>(source);
}
}

double VisualScene::follow(double playheadPpq) noexcept
{
    if (!hasPlayhead)
    {
        hasPlayhead = true;
        lastPlayhead = playheadPpq;
        return playheadPpq;
    }

    if (playheadPpq < lastPlayhead - kJumpToleranceBeats)
        reset();

    lastPlayhead = hasPlayhead ? std::max(playheadPpq, lastPlayhead) : playheadPpq;
    hasPlayhead = true;
    return lastPlayhead;
}

void VisualScene::reset() noexcept
{
    for (auto& trail : trails)
        trail.clear();
    glows.clear();
    hasPlayhead = false;
}

void VisualScene::addNote(const NoteVisualEvent& event) noexcept
{
    glows.push(event);
}

void VisualScene::build(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform, float pixelScale) noexcept
{
    pathCount = 0;
    nodeCount = 0;
    drawCommands.clear();
    activeVoices = std::min<int>(snapshot.voiceCount, kMaxVoices);

    recordTrails(snapshot, transform.playhead());
    buildGrid(snapshot, transform);
    addTrails(snapshot, transform, pixelScale);
    addPlannedPaths(snapshot, transform, pixelScale);
    addChordNodes(snapshot, transform, pixelScale);
    addArpeggio(transform, pixelScale);
    addImprovisation(transform, pixelScale);
    addPlayhead(transform, pixelScale);
    addGlows(transform, pixelScale);
}

void VisualScene::recordTrails(const ChordVoiceSnapshot& snapshot, double playhead) noexcept
{
    for (int voice = 0; voice < activeVoices; ++voice)
    {
        auto& trail = trails[static_cast<std::size_t>(voice)];
        const auto note = static_cast<float>(snapshot.voices[static_cast<std::size_t>(voice)].currentNote);

        if (trail.size() == 0)
        {
            trail.push({playhead, note});
            continue;
        }

        const TrailPoint previous = trail.last();
        if (previous.note == note)
            continue;

        trail.push({std::max(previous.ppq, playhead - kTrailTransitionBeats), previous.note});
        trail.push({playhead, note});
    }
}

void VisualScene::buildGrid(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform) noexcept
{
    const bool hasChord = snapshot.voiceCount > 0;
    const double chordStart = snapshot.ppq - snapshot.beatInChord;
    gridState = {transform.lowestPitch(),
                 transform.highestPitch(),
                 hasChord ? snapshot.currentChordMask : 0,
                 hasChord ? snapshot.scaleMask : 0,
                 hasChord ? snapshot.nextChordMask : 0,
                 static_cast<float>(transform.playhead()),
                 transform.pixelsPerBeat(),
                 transform.playheadX(),
                 hasChord ? transform.x(chordStart + static_cast<double>(snapshot.chordLength))
                          : transform.width() + transform.pixelsPerBeat()};
}

void VisualScene::addTrails(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform,
                            float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kTrailHalfWidth * pixelScale, kNoDash);
    const double playhead = transform.playhead();
    const double firstVisible = transform.firstVisiblePpq();

    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        const auto& trail = trails[static_cast<std::size_t>(voice)];
        const juce::Colour colour = Palette::voices[static_cast<std::size_t>(voice)];

        for (int index = 0; index + 1 < trail.size(); ++index)
        {
            const TrailPoint from = trail.at(index);
            const TrailPoint to = trail.at(index + 1);
            if (to.ppq < firstVisible || (to.ppq == from.ppq && to.note == from.note))
                continue;
            addPath(PathGeometry::segment(transform.point(from.ppq, from.note), transform.point(to.ppq, to.note)),
                    rgba(colour, kTrailAlpha * fadeWithAge(playhead - to.ppq, kTrailFadeBeats)));
        }

        if (voice >= activeVoices || trail.size() == 0 || trail.last().ppq >= playhead)
            continue;

        const TrailPoint tail = trail.last();
        const auto current = static_cast<float>(snapshot.voices[static_cast<std::size_t>(voice)].currentNote);
        addPath(PathGeometry::segment(transform.point(tail.ppq, tail.note), transform.point(playhead, current)),
                rgba(colour, kTrailAlpha));
    }
    finishCommand();
}

void VisualScene::addPlannedPaths(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform,
                                  float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kPlannedHalfWidth * pixelScale, kDashed);
    const double chordStart = snapshot.ppq - snapshot.beatInChord;
    VoiceSegments segments;

    for (int voice = 0; voice < activeVoices; ++voice)
    {
        PathGeometry::plannedVoicePath(snapshot.voices[static_cast<std::size_t>(voice)], chordStart, transform,
                                       segments);
        const Rgba colour = rgba(Palette::voices[static_cast<std::size_t>(voice)], kPlannedAlpha);
        for (const auto& curve : segments)
            addPath(curve, colour);
    }
    finishCommand();
}

void VisualScene::addChordNodes(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform,
                                float pixelScale) noexcept
{
    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    const double chordEnd = snapshot.ppq - snapshot.beatInChord + static_cast<double>(snapshot.chordLength);
    const double beatPhase = transform.playhead() - std::floor(transform.playhead());
    const float pulse = kUnitScale + kTargetPulseDepth * std::sin(kFullTurn * static_cast<float>(beatPhase));

    for (int voice = 0; voice < activeVoices; ++voice)
    {
        const auto& state = snapshot.voices[static_cast<std::size_t>(voice)];
        addNode(transform.point(transform.playhead(), static_cast<float>(state.currentNote)),
                kChordNodeRadius * pixelScale, false, rgba(Palette::voices[static_cast<std::size_t>(voice)], kOpaque));
        addNode(transform.point(chordEnd, static_cast<float>(state.targetNote)),
                kTargetRingRadius * pixelScale * pulse, true, rgba(Palette::targetGreen, kOpaque));
    }
    finishCommand();
}

void VisualScene::addArpeggio(const ViewTransform& transform, float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kArcHalfWidth * pixelScale, kNoDash);
    const float lift = transform.rowHeight() * kArcLiftRows;
    const NoteVisualEvent* previous = nullptr;

    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (!isSource(event, NoteSource::Arpeggio))
            continue;
        if (previous != nullptr && isVisible(event.ppq, transform) && event.ppq - previous->ppq <= kArcMaximumGapBeats)
            addPath(PathGeometry::arc(transform.point(previous->ppq, previous->note),
                                      transform.point(event.ppq, event.note), lift),
                    rgba(Palette::arpCyan, kArcAlpha));
        previous = &event;
    }
    finishCommand();

    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (isSource(event, NoteSource::Arpeggio) && isVisible(event.ppq, transform))
            addNode(transform.point(event.ppq, event.note), kArpNodeRadius * pixelScale, false,
                    rgba(Palette::arpCyan, kOpaque));
    }
    finishCommand();
}

void VisualScene::addImprovisation(const ViewTransform& transform, float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kTailHalfWidth * pixelScale, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (!isSource(event, NoteSource::Improvisation) || !isVisible(event.ppq, transform))
            continue;

        const double length = std::max(static_cast<double>(event.lengthBeats), kMinimumTailBeats);
        const double slice = length / kCometSlices;
        for (int part = 0; part < kCometSlices; ++part)
        {
            const double from = event.ppq + slice * part;
            addPath(PathGeometry::line(transform.point(from, event.note), transform.point(from + slice, event.note)),
                    rgba(Palette::improvMagenta, kTailAlphas[static_cast<std::size_t>(part)]));
        }
    }
    finishCommand();

    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (isSource(event, NoteSource::Improvisation) && isVisible(event.ppq, transform))
            addNode(transform.point(event.ppq, event.note),
                    (kCometMinimumRadius + kCometVelocityRadius * velocityAmount(event)) * pixelScale, false,
                    rgba(Palette::improvMagenta, kOpaque));
    }
    finishCommand();
}

void VisualScene::addPlayhead(const ViewTransform& transform, float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kPlayheadHalfWidth * pixelScale, kNoDash);
    addPath(PathGeometry::line({transform.playheadX(), 0.0f}, {transform.playheadX(), transform.height()}),
            rgba(Palette::accentAmber, kPlayheadAlpha));
    finishCommand();
}

void VisualScene::addGlows(const ViewTransform& transform, float pixelScale) noexcept
{
    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        const double age = transform.playhead() - event.ppq;
        if (age < 0.0 || age > kGlowBeats)
            continue;

        const float fade = fadeWithAge(age, kGlowBeats);
        addNode({transform.playheadX(), transform.y(event.note)},
                kGlowRadius * pixelScale * (kUnitScale + kGlowGrowth * static_cast<float>(age / kGlowBeats)), false,
                rgba(sourceColour(event), kGlowAlpha * fade * velocityAmount(event)));
    }
    finishCommand();
}

void VisualScene::beginCommand(DrawKind kind, float halfWidth, float dash) noexcept
{
    drawCommands.push_back({kind, kind == DrawKind::Paths ? pathCount : nodeCount, 0, halfWidth, dash});
}

void VisualScene::finishCommand() noexcept
{
    auto& command = drawCommands[drawCommands.size() - 1];
    command.count = (command.kind == DrawKind::Paths ? pathCount : nodeCount) - command.first;
}

void VisualScene::addPath(const BezierSegment& curve, Rgba colour) noexcept
{
    if (pathCount < kPathCapacity)
        pathInstances[static_cast<std::size_t>(pathCount++)] = {curve, colour};
}

void VisualScene::addNode(ViewPoint centre, float radius, bool ring, Rgba colour) noexcept
{
    if (nodeCount < kNodeCapacity)
        nodeInstances[static_cast<std::size_t>(nodeCount++)] = {centre.x, centre.y, radius, ring ? kRingShape : kDiscShape,
                                                                colour};
}

bool VisualScene::isVisible(double ppq, const ViewTransform& transform) const noexcept
{
    return ppq >= transform.firstVisiblePpq() - kNoteMarginBeats && ppq <= transform.lastVisiblePpq();
}
}
