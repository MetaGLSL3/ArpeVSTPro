#pragma once

#include <cstdint>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Performance/Grid.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct ImprovSettings
{
    GridRate rate = GridRate::Sixteenth;
    double swing = 0.0;
    float density = 0.45f;
    float tension = 0.5f;
    float chromatic = 0.2f;
    bool approach = true;
    int phraseBars = 2;
    float rest = 0.25f;
    int low = 60;
    int high = 96;
    std::uint64_t seed = 1;
    bool seedLock = true;
    float gate = 0.7f;
    Meter meter{};
    float syncopation = 0.35f;
    float rhythmVariety = 0.5f;
    float creativity = 0.5f;
    float leaps = 0.35f;
    float motif = 0.5f;
    ImprovStyle style = ImprovStyle::Bebop;
    ImprovSafety safety = ImprovSafety::Free;
    ArticulationMode articulation = ArticulationMode::Normal;
    float feelMilliseconds = 0.0f;
    float humanize = 0.3f;
    bool expression = false;
    int bendRange = 2;
    float intensity = 0.5f;
    bool build = false;
    int buildBars = 32;
    InteractionMode interaction = InteractionMode::Off;
    int tradeBars = 4;
    HarmonyInterval harmony = HarmonyInterval::Third;
    int leadChannel = kAnyLeadChannel;
    int splitNote = 60;
    float intensityOverride = -1.0f;

    friend bool operator==(const ImprovSettings&, const ImprovSettings&) = default;
};
}
