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

constexpr float kBassHalfWidth = 3.0f;
constexpr float kBassAlpha = 0.85f;
constexpr float kBassNodeRadius = 3.0f;
constexpr double kBassJoinBeats = 4.0;
constexpr float kCompRowFill = 0.4f;
constexpr float kCompAlpha = 0.35f;
constexpr double kMinimumBlockBeats = 0.125;
constexpr float kDrumHalfWidth = 1.5f;
constexpr float kDrumAlpha = 0.9f;
constexpr float kDrumTickFloor = 0.35f;
constexpr float kLaneMargin = 2.0f;

constexpr float kPlannedPhraseAlpha = 0.3f;
constexpr float kPlannedPhraseHalfWidth = 4.0f;
constexpr float kStructuralRingRadius = 6.0f;
constexpr float kStructuralAlpha = 0.7f;
constexpr float kMotifRingRadius = 9.0f;
constexpr float kMotifAlpha = 0.85f;
constexpr float kGoldenRatioConjugate = 0.618034f;
constexpr float kMotifSaturation = 0.7f;
constexpr float kMotifBrightness = 1.0f;

constexpr float kLeadNodeRadius = 5.0f;
constexpr float kLinkHalfWidth = 2.0f;
constexpr float kLinkAlpha = 0.7f;
constexpr float kLinkLiftRows = 2.0f;

Rgba rgba(juce::Colour colour, float alpha) noexcept
{
    return {colour.getFloatRed(), colour.getFloatGreen(), colour.getFloatBlue(), alpha};
}

juce::Colour sourceColour(const NoteVisualEvent& event) noexcept
{
    if (event.source == kLeadVisualSource)
        return juce::Colours::white;
    if (event.source == static_cast<std::uint8_t>(PartId::Voices))
        return Palette::voices[static_cast<std::size_t>(event.voice % kMaxVoices)];
    return Palette::parts[static_cast<std::size_t>(event.source % kPartCount)];
}

juce::Colour partColour(PartId part) noexcept
{
    return Palette::parts[indexOf(part)];
}

juce::Colour motifColour(std::uint8_t motif) noexcept
{
    const float hue = std::fmod(static_cast<float>(motif) * kGoldenRatioConjugate, 1.0f);
    return juce::Colour::fromHSV(hue, kMotifSaturation, kMotifBrightness, 1.0f);
}

float velocityAmount(const NoteVisualEvent& event) noexcept
{
    return static_cast<float>(event.velocity) / kMaximumVelocity;
}

float fadeWithAge(double age, double span) noexcept
{
    return static_cast<float>(std::clamp(1.0 - age / span, 0.0, 1.0));
}

bool isSource(const NoteVisualEvent& event, PartId source) noexcept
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
    addBand(transform, pixelScale);
    addArpeggio(transform, pixelScale);
    addPlannedPhrase(snapshot, transform, pixelScale);
    addImprovisation(transform, pixelScale);
    addInteraction(transform, pixelScale);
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
        if (!isSource(event, PartId::Arp))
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
        if (isSource(event, PartId::Arp) && isVisible(event.ppq, transform))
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
        if (!isSource(event, PartId::Improv) || !isVisible(event.ppq, transform))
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
        if (isSource(event, PartId::Improv) && isVisible(event.ppq, transform))
            addNode(transform.point(event.ppq, event.note),
                    (kCometMinimumRadius + kCometVelocityRadius * velocityAmount(event)) * pixelScale, false,
                    rgba(Palette::improvMagenta, kOpaque));
    }
    finishCommand();
}

float VisualScene::drumLaneBottom(const ViewTransform& transform) const noexcept
{
    return transform.height() - kLaneMargin;
}

float VisualScene::bassLaneY(int note, const ViewTransform& transform) const noexcept
{
    const float drumLane = transform.height() * kDrumLaneFraction;
    const float laneBottom = transform.height() - drumLane - kLaneMargin;
    const float laneHeight = transform.height() * kBassLaneFraction;
    const float position = static_cast<float>(std::clamp(note, kBassLowestNote, kBassHighestNote) - kBassLowestNote) /
                           static_cast<float>(kBassHighestNote - kBassLowestNote);
    return laneBottom - position * laneHeight;
}

void VisualScene::addBand(const ViewTransform& transform, float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kBassHalfWidth * pixelScale, kNoDash);
    const NoteVisualEvent* previous = nullptr;
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (!isSource(event, PartId::Bass))
            continue;
        if (previous != nullptr && isVisible(event.ppq, transform) && event.ppq - previous->ppq <= kBassJoinBeats)
        {
            const ViewPoint from{transform.x(previous->ppq), bassLaneY(previous->note, transform)};
            const ViewPoint corner{transform.x(event.ppq), bassLaneY(previous->note, transform)};
            const ViewPoint to{transform.x(event.ppq), bassLaneY(event.note, transform)};
            addPath(PathGeometry::line(from, corner), rgba(partColour(PartId::Bass), kBassAlpha));
            addPath(PathGeometry::line(corner, to), rgba(partColour(PartId::Bass), kBassAlpha));
        }
        previous = &event;
    }
    finishCommand();

    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (isSource(event, PartId::Bass) && isVisible(event.ppq, transform))
            addNode({transform.x(event.ppq), bassLaneY(event.note, transform)}, kBassNodeRadius * pixelScale, false,
                    rgba(partColour(PartId::Bass), kOpaque));
    }
    finishCommand();

    beginCommand(DrawKind::Paths, transform.rowHeight() * kCompRowFill, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (!isSource(event, PartId::Comp) || !isVisible(event.ppq, transform))
            continue;
        const double length = std::max(static_cast<double>(event.lengthBeats), kMinimumBlockBeats);
        const auto note = static_cast<float>(event.note);
        addPath(PathGeometry::line(transform.point(event.ppq, note), transform.point(event.ppq + length, note)),
                rgba(partColour(PartId::Comp), kCompAlpha));
    }
    finishCommand();

    beginCommand(DrawKind::Paths, kDrumHalfWidth * pixelScale, kNoDash);
    const float laneHeight = transform.height() * kDrumLaneFraction;
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (!isSource(event, PartId::Drums) || !isVisible(event.ppq, transform))
            continue;
        const float x = transform.x(event.ppq);
        const float tick = laneHeight * (kDrumTickFloor + (kUnitScale - kDrumTickFloor) * velocityAmount(event));
        addPath(PathGeometry::line({x, drumLaneBottom(transform)}, {x, drumLaneBottom(transform) - tick}),
                rgba(partColour(PartId::Drums), kDrumAlpha));
    }
    finishCommand();
}

void VisualScene::addPlannedPhrase(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform,
                                   float pixelScale) noexcept
{
    const int count = std::min<int>(snapshot.plannedCount, kMaxPlannedNotes);
    const double playhead = transform.playhead();
    beginCommand(DrawKind::Paths, kPlannedPhraseHalfWidth * pixelScale, kNoDash);
    for (int index = 0; index < count; ++index)
    {
        const auto& note = snapshot.planned[static_cast<std::size_t>(index)];
        if (note.ppq < playhead || !isVisible(note.ppq, transform))
            continue;
        const double length = std::max(static_cast<double>(note.length), kMinimumTailBeats);
        const auto pitch = static_cast<float>(note.note);
        addPath(PathGeometry::line(transform.point(note.ppq, pitch), transform.point(note.ppq + length, pitch)),
                rgba(Palette::improvMagenta, kPlannedPhraseAlpha));
    }
    finishCommand();

    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    for (int index = 0; index < count; ++index)
    {
        const auto& note = snapshot.planned[static_cast<std::size_t>(index)];
        if (note.ppq < playhead || !isVisible(note.ppq, transform))
            continue;
        const auto centre = transform.point(note.ppq, static_cast<float>(note.note));
        if (note.structural)
            addNode(centre, kStructuralRingRadius * pixelScale, true, rgba(Palette::improvMagenta, kStructuralAlpha));
        if (note.motif > 0)
            addNode(centre, kMotifRingRadius * pixelScale, true, rgba(motifColour(note.motif), kMotifAlpha));
    }
    finishCommand();
}

void VisualScene::addInteraction(const ViewTransform& transform, float pixelScale) noexcept
{
    beginCommand(DrawKind::Paths, kLinkHalfWidth * pixelScale, kDashed);
    const float lift = transform.rowHeight() * kLinkLiftRows;
    const NoteVisualEvent* lead = nullptr;
    bool answered = true;
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (event.source == kLeadVisualSource)
        {
            lead = &event;
            answered = false;
            continue;
        }
        if (!isSource(event, PartId::Improv) || lead == nullptr || answered || event.ppq < lead->ppq)
            continue;
        answered = true;
        if (event.ppq - lead->ppq > kAnswerWindowBeats || !isVisible(event.ppq, transform))
            continue;
        addPath(PathGeometry::arc(transform.point(lead->ppq, lead->note), transform.point(event.ppq, event.note), lift),
                rgba(juce::Colours::white, kLinkAlpha));
    }
    finishCommand();

    beginCommand(DrawKind::Nodes, kUnusedWidth, kNoDash);
    for (int index = 0; index < glows.size(); ++index)
    {
        const auto& event = glows.at(index);
        if (event.source == kLeadVisualSource && isVisible(event.ppq, transform))
            addNode(transform.point(event.ppq, event.note), kLeadNodeRadius * pixelScale, false,
                    rgba(juce::Colours::white, kOpaque));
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
