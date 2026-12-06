#include "Core/Improv/MelodicDevices.h"

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kHighestNote = 127;
constexpr int kBluesMinorThird = 3;
constexpr int kBluesMajorThird = 4;
constexpr int kBluesFlatFifth = 6;
constexpr int kBluesFifth = 7;

bool inMask(std::uint16_t mask, int note) noexcept
{
    return (mask >> pitchClassOf(note) & 1u) != 0;
}
}

int MelodicDevices::scaleStep(const DeviceContext& context, int from, int direction) noexcept
{
    for (int pitch = from + direction; pitch >= 0 && pitch <= kHighestNote; pitch += direction)
        if (inMask(context.scaleMask, pitch))
            return pitch;
    return from;
}

DevicePitches MelodicDevices::enclosure(const DeviceContext& context) noexcept
{
    DevicePitches pitches;
    pitches.push_back(scaleStep(context, context.target, 1));
    pitches.push_back(context.target - 1);
    pitches.push_back(context.target);
    return pitches;
}

DevicePitches MelodicDevices::diatonicEnclosure(const DeviceContext& context) noexcept
{
    DevicePitches pitches;
    pitches.push_back(scaleStep(context, context.target, 1));
    pitches.push_back(scaleStep(context, context.target, -1));
    pitches.push_back(context.target);
    return pitches;
}

DevicePitches MelodicDevices::chromaticApproach(const DeviceContext& context) noexcept
{
    DevicePitches pitches;
    pitches.push_back(context.target - 1);
    pitches.push_back(context.target);
    return pitches;
}

DevicePitches MelodicDevices::doubleChromatic(const DeviceContext& context) noexcept
{
    DevicePitches pitches;
    pitches.push_back(context.target - 2);
    pitches.push_back(context.target - 1);
    pitches.push_back(context.target);
    return pitches;
}

DevicePitches MelodicDevices::diatonicApproach(const DeviceContext& context) noexcept
{
    DevicePitches pitches;
    pitches.push_back(scaleStep(context, context.target, -1));
    pitches.push_back(context.target);
    return pitches;
}

DevicePitches MelodicDevices::bebopRun(const DeviceContext& context, int count) noexcept
{
    DevicePitches ascending;
    ascending.push_back(context.target);
    for (int index = 1; index < count && index < 8; ++index)
        ascending.push_back(scaleStep(context, ascending[static_cast<std::size_t>(index) - 1], 1));

    DevicePitches descending;
    for (std::size_t index = ascending.size(); index > 0; --index)
        descending.push_back(ascending[index - 1]);
    return descending;
}

DevicePitches MelodicDevices::arpeggio(int third, int fifth, int seventh, int ninth, int start) noexcept
{
    DevicePitches pitches;
    int previous = start - 1;
    for (const int pitchClass : {third, fifth, seventh, ninth})
    {
        int pitch = previous + 1;
        while (pitchClassOf(pitch) != pitchClass)
            ++pitch;
        pitches.push_back(pitch);
        previous = pitch;
    }
    return pitches;
}

DevicePitches MelodicDevices::neighbourTurn(const DeviceContext& context) noexcept
{
    DevicePitches pitches;
    pitches.push_back(scaleStep(context, context.target, 1));
    pitches.push_back(context.target);
    pitches.push_back(scaleStep(context, context.target, -1));
    pitches.push_back(context.target);
    return pitches;
}

DevicePitches MelodicDevices::bluesLick(int rootPitch) noexcept
{
    DevicePitches pitches;
    pitches.push_back(rootPitch + kBluesMinorThird);
    pitches.push_back(rootPitch + kBluesMajorThird);
    pitches.push_back(rootPitch + kBluesFlatFifth);
    pitches.push_back(rootPitch + kBluesFifth);
    return pitches;
}

bool MelodicDevices::fits(const DevicePitches& pitches, int low, int high) noexcept
{
    for (const int pitch : pitches)
        if (pitch < low || pitch > high)
            return false;
    return pitches.size() > 0;
}
}
