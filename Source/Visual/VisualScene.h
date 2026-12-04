#pragma once

#include <array>
#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Core/Snapshot/NoteVisualEvent.h"
#include "Visual/PathGeometry.h"
#include "Visual/ViewTransform.h"

namespace arpe
{
struct Rgba
{
    float red;
    float green;
    float blue;
    float alpha;
};

struct PathInstance
{
    BezierSegment curve;
    Rgba colour;
};

struct NodeInstance
{
    float x;
    float y;
    float radius;
    float ring;
    Rgba colour;
};

enum class DrawKind
{
    Paths,
    Nodes
};

struct DrawCommand
{
    DrawKind kind;
    int first;
    int count;
    float halfWidth;
    float dash;
};

struct GridState
{
    float pitchLow;
    float pitchHigh;
    int chordMask;
    int scaleMask;
    int nextMask;
    float beatOffset;
    float pixelsPerBeat;
    float playheadX;
    float changeX;
};

template <typename T, int Capacity>
class HistoryRing
{
public:
    static constexpr int kCapacity = Capacity;

    void push(const T& value) noexcept
    {
        items[static_cast<std::size_t>(next)] = value;
        next = (next + 1) % Capacity;
        count = count < Capacity ? count + 1 : Capacity;
    }

    void clear() noexcept
    {
        next = 0;
        count = 0;
    }

    int size() const noexcept { return count; }
    const T& at(int oldestFirstIndex) const noexcept
    {
        return items[static_cast<std::size_t>((next - count + oldestFirstIndex + Capacity) % Capacity)];
    }
    const T& last() const noexcept { return at(count - 1); }

private:
    std::array<T, static_cast<std::size_t>(Capacity)> items{};
    int next = 0;
    int count = 0;
};

struct TrailPoint
{
    double ppq;
    float note;
};

class VisualScene
{
public:
    static constexpr int kTrailCapacity = 1024;
    static constexpr int kGlowCapacity = 2048;
    static constexpr int kCometSlices = 4;
    static constexpr int kGlowPathKinds = 5;
    static constexpr int kGlowNodeKinds = 5;
    static constexpr int kPathCapacity = kMaxVoices * kTrailCapacity + kMaxVoices * kMaxWaypoints +
                                         kGlowCapacity * (kGlowPathKinds + kCometSlices) + kMaxPlannedNotes + 1;
    static constexpr int kNodeCapacity = kMaxVoices * 2 + kGlowCapacity * kGlowNodeKinds + kMaxPlannedNotes * 2;
    static constexpr int kCommandCapacity = 32;
    static constexpr int kBassLowestNote = 28;
    static constexpr int kBassHighestNote = 60;
    static constexpr float kBassLaneFraction = 0.14f;
    static constexpr float kDrumLaneFraction = 0.06f;
    static constexpr double kAnswerWindowBeats = 8.0;
    static constexpr double kJumpToleranceBeats = 0.5;
    static constexpr float kNodeGlowExtent = 3.0f;

    double follow(double playheadPpq) noexcept;
    void addNote(const NoteVisualEvent& event) noexcept;
    void build(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform, float pixelScale) noexcept;
    void reset() noexcept;

    const PathInstance* paths() const noexcept { return pathInstances.data(); }
    const NodeInstance* nodes() const noexcept { return nodeInstances.data(); }
    const FixedVector<DrawCommand, kCommandCapacity>& commands() const noexcept { return drawCommands; }
    const GridState& grid() const noexcept { return gridState; }
    int trailSize(int voice) const noexcept { return trails[static_cast<std::size_t>(voice)].size(); }
    int glowSize() const noexcept { return glows.size(); }
    float bassLaneY(int note, const ViewTransform& transform) const noexcept;
    float drumLaneBottom(const ViewTransform& transform) const noexcept;

private:
    void recordTrails(const ChordVoiceSnapshot& snapshot, double playhead) noexcept;
    void buildGrid(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform) noexcept;
    void addTrails(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform, float pixelScale) noexcept;
    void addPlannedPaths(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform,
                         float pixelScale) noexcept;
    void addChordNodes(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform, float pixelScale) noexcept;
    void addArpeggio(const ViewTransform& transform, float pixelScale) noexcept;
    void addImprovisation(const ViewTransform& transform, float pixelScale) noexcept;
    void addBand(const ViewTransform& transform, float pixelScale) noexcept;
    void addPlannedPhrase(const ChordVoiceSnapshot& snapshot, const ViewTransform& transform,
                          float pixelScale) noexcept;
    void addInteraction(const ViewTransform& transform, float pixelScale) noexcept;
    void addPlayhead(const ViewTransform& transform, float pixelScale) noexcept;
    void addGlows(const ViewTransform& transform, float pixelScale) noexcept;

    void beginCommand(DrawKind kind, float halfWidth, float dash) noexcept;
    void finishCommand() noexcept;
    void addPath(const BezierSegment& curve, Rgba colour) noexcept;
    void addNode(ViewPoint centre, float radius, bool ring, Rgba colour) noexcept;
    bool isVisible(double ppq, const ViewTransform& transform) const noexcept;

    std::array<HistoryRing<TrailPoint, kTrailCapacity>, kMaxVoices> trails{};
    HistoryRing<NoteVisualEvent, kGlowCapacity> glows{};
    std::array<PathInstance, kPathCapacity> pathInstances{};
    std::array<NodeInstance, kNodeCapacity> nodeInstances{};
    FixedVector<DrawCommand, kCommandCapacity> drawCommands{};
    GridState gridState{};
    int pathCount = 0;
    int nodeCount = 0;
    int activeVoices = 0;
    double lastPlayhead = 0.0;
    bool hasPlayhead = false;
};
}
