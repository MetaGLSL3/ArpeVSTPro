#pragma once

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Visual/ViewTransform.h"

namespace arpe
{
struct BezierSegment
{
    ViewPoint start;
    ViewPoint startControl;
    ViewPoint endControl;
    ViewPoint end;
};

using VoiceSegments = FixedVector<BezierSegment, kMaxWaypoints>;

namespace PathGeometry
{
BezierSegment segment(ViewPoint start, ViewPoint end) noexcept;
BezierSegment arc(ViewPoint start, ViewPoint end, float lift) noexcept;
BezierSegment line(ViewPoint start, ViewPoint end) noexcept;
ViewPoint evaluate(const BezierSegment& segment, float t) noexcept;

void plannedVoicePath(const VoiceState& voice, double chordStartPpq, const ViewTransform& transform,
                      VoiceSegments& output) noexcept;
}
}
