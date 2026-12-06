#pragma once

#include "Core/Band/DrumKit.h"
#include "Core/Band/GrooveLibrary.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
class GrooveLibrary2
{
public:
    static constexpr int kTicksPerQuarter = DrumKit::kTicksPerQuarter;
    static constexpr int kTicksPerEighth = kTicksPerQuarter / 2;
    static constexpr int kTicksPerSixteenth = kTicksPerQuarter / 4;
    static constexpr int kTicksPerTripletEighth = kTicksPerQuarter / 3;
    static constexpr int kTicksPerThirtySecond = kTicksPerQuarter / 8;
    static constexpr int kLegacyScale = kTicksPerQuarter / GrooveLibrary::kTicksPerQuarter;

    static int ticksPerBar(const Meter& meter) noexcept;
    static void convert(const GrooveBar& legacy, float complexity, KitBar& output) noexcept;
};
}
