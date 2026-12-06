#pragma once

#include <cstdint>

#include "Core/FixedVector.h"

namespace arpe
{
using DevicePitches = FixedVector<int, 8>;

struct DeviceContext
{
    int target = 60;
    std::uint16_t scaleMask = 0;
    int low = 0;
    int high = 127;
};

class MelodicDevices
{
public:
    static int scaleStep(const DeviceContext& context, int from, int direction) noexcept;
    static DevicePitches enclosure(const DeviceContext& context) noexcept;
    static DevicePitches diatonicEnclosure(const DeviceContext& context) noexcept;
    static DevicePitches chromaticApproach(const DeviceContext& context) noexcept;
    static DevicePitches doubleChromatic(const DeviceContext& context) noexcept;
    static DevicePitches diatonicApproach(const DeviceContext& context) noexcept;
    static DevicePitches bebopRun(const DeviceContext& context, int count) noexcept;
    static DevicePitches arpeggio(int third, int fifth, int seventh, int ninth, int start) noexcept;
    static DevicePitches neighbourTurn(const DeviceContext& context) noexcept;
    static DevicePitches bluesLick(int rootPitch) noexcept;
    static bool fits(const DevicePitches& pitches, int low, int high) noexcept;
};
}
