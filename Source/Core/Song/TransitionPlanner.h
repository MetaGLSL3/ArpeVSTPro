#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Core/Song/SongPlan.h"
#include "Core/Song/SongTypes.h"

namespace arpe
{
enum class DrumTransition : std::uint8_t
{
    None,
    LightFill,
    ShortFill,
    HalfBarFill,
    FullBarFill,
    SnareBuild,
    StopTime,
    KickCrash
};

struct TransitionSpec
{
    TransitionKind kind;
    DrumTransition drums;
    int spanBars;
    int spanBeats;
    bool silentLastBeat;
    bool crashOnNextDownbeat;

    friend bool operator==(const TransitionSpec&, const TransitionSpec&) = default;
};

struct TransitionWindow
{
    TransitionKind kind = TransitionKind::None;
    double start = 0.0;
    double end = 0.0;
    bool silentLastBeat = false;
};

class TransitionPlanner
{
public:
    static constexpr float kFillUpgradeJump = 0.4f;
    static constexpr float kJumpTolerance = 1.0e-4f;
    static constexpr double kBeatLength = 1.0;

    static TransitionSpec rule(SectionType from, SectionType to) noexcept;
    static TransitionSpec cadence() noexcept;
    static TransitionSpec choose(SectionType from, SectionType to, float intensityJump) noexcept;
    static TransitionSpec specOf(const SongPlan& plan, std::size_t sectionIndex) noexcept;
    static void assign(std::vector<SongSection>& sections) noexcept;

    static double spanBeats(const TransitionSpec& spec, double beatsPerBar, int sectionBars) noexcept;
    static TransitionWindow windowOf(const SongPlan& plan, std::size_t sectionIndex, double beatsPerBar) noexcept;
};
}
