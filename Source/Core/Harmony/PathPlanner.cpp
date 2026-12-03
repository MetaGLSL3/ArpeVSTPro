#include "Core/Harmony/PathPlanner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kLowestMidiNote = 0;
constexpr int kHighestMidiNote = 127;
constexpr int kMidiNoteCount = kHighestMidiNote + 1;
constexpr int kSuspensionDistanceLimit = 2;
constexpr int kScaleWalkDistanceLimit = 5;
constexpr float kMaximumSuspensionDelay = 1.0f;
constexpr float kHalf = 0.5f;
constexpr float kBeatEpsilon = 1.0e-4f;
constexpr unsigned kAllSemitones = kFullPitchClassMask;

using NoteList = FixedVector<int, kMidiNoteCount>;

bool isInScale(unsigned mask, int note) noexcept
{
    return (mask >> pitchClassOf(note) & 1u) != 0;
}

bool isMidiNote(int note) noexcept
{
    return note >= kLowestMidiNote && note <= kHighestMidiNote;
}

std::optional<int> scaleNoteAbove(unsigned mask, int note) noexcept
{
    for (int candidate = note + 1; candidate <= kHighestMidiNote; ++candidate)
        if (isInScale(mask, candidate))
            return candidate;
    return std::nullopt;
}

int approachNote(const PathRequest& request) noexcept
{
    const bool fromBelow = request.to >= request.from;
    const int preferred = fromBelow ? request.to - 1 : request.to + 1;
    return isMidiNote(preferred) ? preferred : (fromBelow ? request.to + 1 : request.to - 1);
}

NoteList notesBetween(int from, int to, unsigned mask) noexcept
{
    NoteList notes;
    const int direction = to > from ? 1 : -1;
    for (int note = from + direction; note != to && from != to; note += direction)
        if (isInScale(mask, note))
            notes.push_back(note);
    return notes;
}

void addPoint(VoicePath& path, float beat, int note, const Chord& chord, std::uint8_t flags) noexcept
{
    path.points.push_back(Waypoint{beat, static_cast<std::uint8_t>(note), roleOf(chord, note), flags});
}

void addWalk(VoicePath& path, const PathRequest& request, unsigned mask, int maximumNotes) noexcept
{
    const NoteList between = notesBetween(request.from, request.to, mask);
    const auto available = static_cast<int>(between.size());
    const int count = std::min(available, maximumNotes);

    for (int index = 0; index < count; ++index)
    {
        const int source = available > maximumNotes ? ((index + 1) * available) / maximumNotes - 1 : index;
        const float beat = request.chordLength - static_cast<float>(count - index) * request.step;
        addPoint(path, beat, between[static_cast<std::size_t>(source)], request.current, kWaypointPassing);
    }
}
}

int PathPlanner::maximumPathNotes(const PathRequest& request) noexcept
{
    if (request.step <= 0.0f || request.chordLength <= 0.0f || request.span <= 0.0f)
        return 0;

    const float fitting = std::floor(request.chordLength * request.span / request.step + kBeatEpsilon);
    return std::min(kMaxPathNotes, static_cast<int>(fitting));
}

PathStyle PathPlanner::resolveStyle(const PathRequest& request) noexcept
{
    PathStyle style = request.style;

    if (style == PathStyle::Auto)
    {
        const int distance = std::abs(request.to - request.from);
        if (distance == 0)
            style = PathStyle::Direct;
        else if (distance <= kSuspensionDistanceLimit)
            style = roleOf(request.current, request.from) == ToneRole::Seventh ? PathStyle::Suspension
                                                                                : PathStyle::Approach;
        else if (distance <= kScaleWalkDistanceLimit)
            style = PathStyle::ScaleWalk;
        else
            style = PathStyle::Enclosure;
    }

    const int maximumNotes = maximumPathNotes(request);
    if (maximumNotes == 0)
        return PathStyle::Direct;

    const bool enclosureFits = maximumNotes > 1 && scaleNoteAbove(scaleMask(request.current), request.to).has_value() &&
                               request.to > kLowestMidiNote;
    if (style == PathStyle::Enclosure && !enclosureFits)
        return PathStyle::Approach;

    return style;
}

int PathPlanner::noteAt(const VoicePath& path, double beat) noexcept
{
    int note = path.from;
    for (const Waypoint& point : path.points)
    {
        if (static_cast<double>(point.beat) > beat)
            break;
        note = point.note;
    }
    return note;
}

VoicePath PathPlanner::plan(const PathRequest& request) noexcept
{
    const PathStyle style = resolveStyle(request);
    const float length = request.chordLength;
    VoicePath path{static_cast<std::uint8_t>(request.from), static_cast<std::uint8_t>(request.to), style, {}};

    addPoint(path, 0.0f, request.from, request.current, 0);

    switch (style)
    {
    case PathStyle::ScaleWalk:
        addWalk(path, request, scaleMask(request.current), maximumPathNotes(request));
        break;
    case PathStyle::Chromatic:
        addWalk(path, request, kAllSemitones, maximumPathNotes(request));
        break;
    case PathStyle::Approach:
        addPoint(path, length - request.step, approachNote(request), request.current, kWaypointApproach);
        break;
    case PathStyle::Enclosure:
        addPoint(path, length - 2.0f * request.step, *scaleNoteAbove(scaleMask(request.current), request.to),
                 request.current, kWaypointApproach);
        addPoint(path, length - request.step, request.to - 1, request.current, kWaypointApproach);
        break;
    case PathStyle::Suspension:
    {
        const float delay = std::min(kMaximumSuspensionDelay, request.nextLength * kHalf);
        addPoint(path, length, request.from, request.next, kWaypointSuspended);
        addPoint(path, length + delay, request.to, request.next, kWaypointTarget);
        return path;
    }
    case PathStyle::Auto:
    case PathStyle::Direct:
        break;
    }

    addPoint(path, length, request.to, request.next, kWaypointTarget);
    return path;
}
}
