#pragma once

#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Theory/Chord.h"

namespace arpe
{
enum class PathStyle : std::uint8_t
{
    Auto,
    Direct,
    ScaleWalk,
    Chromatic,
    Approach,
    Enclosure,
    Suspension
};

inline constexpr int kPathStyleCount = 7;

inline constexpr std::uint8_t kWaypointPassing = 1;
inline constexpr std::uint8_t kWaypointApproach = 2;
inline constexpr std::uint8_t kWaypointSuspended = 4;
inline constexpr std::uint8_t kWaypointTarget = 8;

struct Waypoint
{
    float beat;
    std::uint8_t note;
    ToneRole role;
    std::uint8_t flags;
};

struct VoicePath
{
    std::uint8_t from;
    std::uint8_t to;
    PathStyle resolvedStyle;
    FixedVector<Waypoint, kMaxWaypoints> points;
};

struct PathRequest
{
    int from;
    int to;
    Chord current;
    Chord next;
    float chordLength;
    float nextLength;
    float span;
    float step;
    PathStyle style;
};

class PathPlanner
{
public:
    static constexpr int kMaxPathNotes = 14;

    static VoicePath plan(const PathRequest& request) noexcept;
    static PathStyle resolveStyle(const PathRequest& request) noexcept;
    static int maximumPathNotes(const PathRequest& request) noexcept;
    static int noteAt(const VoicePath& path, double beat) noexcept;
};
}
