#include "Visual/PathGeometry.h"

#include <algorithm>

namespace arpe::PathGeometry
{
namespace
{
constexpr float kHalf = 0.5f;
constexpr float kThird = 1.0f / 3.0f;
constexpr float kTwoThirds = 2.0f / 3.0f;
constexpr float kCubicWeight = 3.0f;

float mix(float from, float to, float amount) noexcept
{
    return from + (to - from) * amount;
}

ViewPoint mix(ViewPoint from, ViewPoint to, float amount) noexcept
{
    return {mix(from.x, to.x, amount), mix(from.y, to.y, amount)};
}
}

BezierSegment segment(ViewPoint start, ViewPoint end) noexcept
{
    const float middle = mix(start.x, end.x, kHalf);
    return {start, {middle, start.y}, {middle, end.y}, end};
}

BezierSegment arc(ViewPoint start, ViewPoint end, float lift) noexcept
{
    const float top = std::min(start.y, end.y) - lift;
    return {start, {mix(start.x, end.x, kThird), top}, {mix(start.x, end.x, kTwoThirds), top}, end};
}

BezierSegment line(ViewPoint start, ViewPoint end) noexcept
{
    return {start, mix(start, end, kThird), mix(start, end, kTwoThirds), end};
}

ViewPoint evaluate(const BezierSegment& curve, float t) noexcept
{
    const float u = 1.0f - t;
    const float a = u * u * u;
    const float b = kCubicWeight * u * u * t;
    const float c = kCubicWeight * u * t * t;
    const float d = t * t * t;
    return {a * curve.start.x + b * curve.startControl.x + c * curve.endControl.x + d * curve.end.x,
            a * curve.start.y + b * curve.startControl.y + c * curve.endControl.y + d * curve.end.y};
}

void plannedVoicePath(const VoiceState& voice, double chordStartPpq, const ViewTransform& transform,
                      VoiceSegments& output) noexcept
{
    output.clear();
    ViewPoint start = transform.point(transform.playhead(), static_cast<float>(voice.currentNote));
    const int count = std::min<int>(voice.waypointCount, kMaxWaypoints);

    for (int index = 0; index < count; ++index)
    {
        const auto& waypoint = voice.waypoints[static_cast<std::size_t>(index)];
        const double ppq = chordStartPpq + static_cast<double>(waypoint.beat);
        if (ppq <= transform.playhead())
            continue;

        const ViewPoint end = transform.point(ppq, static_cast<float>(waypoint.note));
        output.push_back(segment(start, end));
        start = end;
    }
}
}
