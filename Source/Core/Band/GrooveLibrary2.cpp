#include "Core/Band/GrooveLibrary2.h"

namespace arpe
{
namespace
{
constexpr float kThresholdEpsilon = 1.0e-4f;
}

int GrooveLibrary2::ticksPerBar(const Meter& meter) noexcept
{
    return GrooveLibrary::ticksPerBar(meter) * kLegacyScale;
}

void GrooveLibrary2::convert(const GrooveBar& legacy, float complexity, KitBar& output) noexcept
{
    for (const auto& hit : legacy)
    {
        if (complexity + kThresholdEpsilon < hit.threshold)
            continue;
        KitHit converted;
        converted.tick = hit.tick * kLegacyScale;
        converted.note = hit.note;
        converted.velocity = hit.velocity;
        converted.limb = DrumKit::limbOf(hit.note);
        converted.lengthTicks = DrumKit::kDefaultLengthTicks;
        output.push_back(converted);
    }
}
}
