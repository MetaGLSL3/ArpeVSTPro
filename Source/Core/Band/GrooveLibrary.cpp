#include "Core/Band/GrooveLibrary.h"

#include <initializer_list>

namespace arpe
{
namespace
{
using namespace GmDrum;

constexpr std::uint8_t kGhost = 40;
constexpr std::uint8_t kSoft = 55;
constexpr std::uint8_t kMedium = 72;
constexpr std::uint8_t kStrong = 92;
constexpr std::uint8_t kAccent = 112;
constexpr int kEighthsPerPair = 2;
constexpr int kQuartersPerCommonBar = 4;
constexpr int kEighthsPerCommonBar = 8;
constexpr int kSixteenthsPerCommonBar = 16;

struct GrooveVoices
{
    std::uint8_t kick;
    std::uint8_t backbeat;
    std::uint8_t pulse;
    std::uint8_t pulseVelocity;
    bool swung;
};

GrooveVoices voicesOf(DrumGroove groove) noexcept
{
    switch (groove)
    {
    case DrumGroove::Swing:
        return {kKick, kPedalHat, kRide, kStrong, true};
    case DrumGroove::JazzBrushes:
        return {kKick, kPedalHat, kSnare, kSoft, true};
    case DrumGroove::Bossa:
        return {kKick, kSideStick, kClosedHat, kMedium, false};
    case DrumGroove::Samba:
        return {kKick, kSideStick, kShaker, kMedium, false};
    case DrumGroove::Funk:
    case DrumGroove::Pop:
    case DrumGroove::Rock:
    case DrumGroove::HalfTime:
        return {kKick, kSnare, kClosedHat, kStrong, false};
    case DrumGroove::Shuffle:
    case DrumGroove::LoFi:
        return {kKick, kSnare, kClosedHat, kMedium, true};
    case DrumGroove::Ballad:
        return {kKick, kSideStick, kClosedHat, kSoft, false};
    case DrumGroove::AmbientPulse:
    case DrumGroove::FollowStyle:
        break;
    }
    return {kKick, kSideStick, kShaker, kSoft, false};
}

void add(GrooveBar& output, std::initializer_list<GrooveHit> hits) noexcept
{
    for (const GrooveHit& hit : hits)
        output.push_back(hit);
}

void eighths(GrooveBar& output, std::uint8_t note, std::uint8_t onBeat, std::uint8_t offBeat,
             float offThreshold = 0.0f) noexcept
{
    for (int eighth = 0; eighth < kEighthsPerCommonBar; ++eighth)
    {
        const bool beat = eighth % kEighthsPerPair == 0;
        output.push_back({eighth * GrooveLibrary::kTicksPerEighth, note, beat ? onBeat : offBeat,
                          beat ? 0.0f : offThreshold});
    }
}

void swungEighths(GrooveBar& output, std::uint8_t note, std::uint8_t onBeat, std::uint8_t offBeat) noexcept
{
    for (int beat = 0; beat < kQuartersPerCommonBar; ++beat)
    {
        const int start = beat * GrooveLibrary::kTicksPerQuarter;
        output.push_back({start, note, onBeat, 0.0f});
        output.push_back({start + GrooveLibrary::kSwungOffbeatTick, note, offBeat, 0.0f});
    }
}

void sixteenths(GrooveBar& output, std::uint8_t note, std::uint8_t accent, std::uint8_t other,
                float otherThreshold) noexcept
{
    for (int step = 0; step < kSixteenthsPerCommonBar; ++step)
    {
        const bool eighth = step % kEighthsPerPair == 0;
        output.push_back({step * GrooveLibrary::kTicksPerSixteenth, note, eighth ? accent : other,
                          eighth ? 0.0f : otherThreshold});
    }
}

void fourFour(DrumGroove groove, GrooveBar& output) noexcept
{
    switch (groove)
    {
    case DrumGroove::Swing:
        add(output, {{0, kRide, kStrong, 0.0f},
                     {12, kRide, kAccent, 0.0f},
                     {20, kRide, kMedium, 0.0f},
                     {24, kRide, kStrong, 0.0f},
                     {36, kRide, kAccent, 0.0f},
                     {44, kRide, kMedium, 0.0f},
                     {12, kPedalHat, kMedium, 0.0f},
                     {36, kPedalHat, kMedium, 0.0f},
                     {0, kKick, kGhost, 0.6f},
                     {12, kKick, kGhost, 0.6f},
                     {24, kKick, kGhost, 0.6f},
                     {36, kKick, kGhost, 0.6f},
                     {32, kSnare, kGhost, 0.4f}});
        break;
    case DrumGroove::JazzBrushes:
        add(output, {{0, kSnare, kSoft, 0.0f},
                     {12, kSnare, kMedium, 0.0f},
                     {20, kSnare, kGhost, 0.0f},
                     {24, kSnare, kSoft, 0.0f},
                     {36, kSnare, kMedium, 0.0f},
                     {44, kSnare, kGhost, 0.0f},
                     {12, kPedalHat, kSoft, 0.0f},
                     {36, kPedalHat, kSoft, 0.0f},
                     {0, kKick, kGhost, 0.5f}});
        break;
    case DrumGroove::Bossa:
        eighths(output, kClosedHat, kMedium, kSoft);
        add(output, {{0, kKick, kStrong, 0.0f},
                     {18, kKick, kMedium, 0.0f},
                     {24, kKick, kStrong, 0.0f},
                     {42, kKick, kMedium, 0.0f},
                     {0, kSideStick, kMedium, 0.0f},
                     {9, kSideStick, kMedium, 0.0f},
                     {18, kSideStick, kMedium, 0.0f},
                     {30, kSideStick, kMedium, 0.0f},
                     {39, kSideStick, kMedium, 0.3f}});
        break;
    case DrumGroove::Samba:
        sixteenths(output, kShaker, kMedium, kSoft, 0.0f);
        add(output, {{0, kKick, kMedium, 0.0f},
                     {12, kKick, kAccent, 0.0f},
                     {24, kKick, kMedium, 0.0f},
                     {36, kKick, kAccent, 0.0f},
                     {0, kSideStick, kStrong, 0.0f},
                     {6, kSideStick, kMedium, 0.3f},
                     {15, kSideStick, kStrong, 0.0f},
                     {21, kSideStick, kMedium, 0.3f},
                     {27, kSideStick, kStrong, 0.0f},
                     {36, kSideStick, kStrong, 0.0f},
                     {42, kSideStick, kMedium, 0.3f}});
        break;
    case DrumGroove::Funk:
        sixteenths(output, kClosedHat, kStrong, kSoft, 0.3f);
        add(output, {{0, kKick, kAccent, 0.0f},
                     {9, kKick, kStrong, 0.0f},
                     {30, kKick, kStrong, 0.4f},
                     {33, kKick, kStrong, 0.0f},
                     {12, kSnare, kAccent, 0.0f},
                     {36, kSnare, kAccent, 0.0f},
                     {21, kSnare, kGhost, 0.5f},
                     {27, kSnare, kGhost, 0.5f},
                     {45, kSnare, kGhost, 0.5f}});
        break;
    case DrumGroove::Pop:
        eighths(output, kClosedHat, kStrong, kMedium);
        add(output, {{0, kKick, kAccent, 0.0f},
                     {24, kKick, kStrong, 0.0f},
                     {30, kKick, kMedium, 0.5f},
                     {12, kSnare, kAccent, 0.0f},
                     {36, kSnare, kAccent, 0.0f}});
        break;
    case DrumGroove::Rock:
        eighths(output, kClosedHat, kStrong, kStrong);
        add(output, {{0, kKick, kAccent, 0.0f},
                     {24, kKick, kAccent, 0.0f},
                     {27, kKick, kStrong, 0.5f},
                     {12, kSnare, kAccent, 0.0f},
                     {36, kSnare, kAccent, 0.0f}});
        break;
    case DrumGroove::HalfTime:
        eighths(output, kClosedHat, kStrong, kMedium);
        add(output, {{0, kKick, kAccent, 0.0f},
                     {33, kKick, kStrong, 0.5f},
                     {24, kSnare, kAccent, 0.0f},
                     {42, kSnare, kGhost, 0.6f}});
        break;
    case DrumGroove::Shuffle:
        swungEighths(output, kClosedHat, kStrong, kMedium);
        add(output, {{0, kKick, kAccent, 0.0f},
                     {24, kKick, kStrong, 0.0f},
                     {12, kSnare, kAccent, 0.0f},
                     {36, kSnare, kAccent, 0.0f},
                     {20, kSnare, kGhost, 0.5f}});
        break;
    case DrumGroove::Ballad:
        eighths(output, kClosedHat, kSoft, kGhost);
        add(output, {{0, kKick, kMedium, 0.0f},
                     {24, kKick, kSoft, 0.3f},
                     {12, kSideStick, kMedium, 0.0f},
                     {36, kSideStick, kMedium, 0.0f}});
        break;
    case DrumGroove::LoFi:
        swungEighths(output, kClosedHat, kMedium, kSoft);
        add(output, {{0, kKick, kStrong, 0.0f},
                     {20, kKick, kMedium, 0.4f},
                     {30, kKick, kStrong, 0.0f},
                     {12, kSnare, kStrong, 0.0f},
                     {36, kSnare, kStrong, 0.0f}});
        break;
    case DrumGroove::AmbientPulse:
    case DrumGroove::FollowStyle:
        eighths(output, kShaker, kSoft, kGhost);
        add(output, {{0, kKick, kMedium, 0.0f}, {24, kKick, kSoft, 0.5f}, {36, kSideStick, kSoft, 0.4f}});
        break;
    }
}

void generic(DrumGroove groove, const Meter& meter, GrooveBar& output) noexcept
{
    const GrooveVoices voices = voicesOf(groove);
    int eighth = 0;
    for (int group = 0; group < meter.groupCount(); ++group)
    {
        const int size = meter.groupEighths(group);
        const int start = eighth * GrooveLibrary::kTicksPerEighth;
        const bool even = group % kEighthsPerPair == 0;
        output.push_back({start, even ? voices.kick : voices.backbeat, group == 0 ? kAccent : kStrong, 0.0f});
        for (int step = 0; step < size; ++step)
        {
            const int position = eighth + step;
            const bool onBeat = step % kEighthsPerPair == 0;
            const bool swingPair = voices.swung && size % kEighthsPerPair == 0 && !onBeat;
            const int straightTick = position * GrooveLibrary::kTicksPerEighth;
            const int swungTick =
                straightTick - GrooveLibrary::kTicksPerEighth + GrooveLibrary::kSwungOffbeatTick;
            const int tick = swingPair ? swungTick : straightTick;
            output.push_back({tick, voices.pulse, step == 0 ? voices.pulseVelocity : kSoft, 0.0f});
        }
        eighth += size;
    }
}
}

DrumGroove GrooveLibrary::resolve(DrumGroove groove, ImprovStyle followed) noexcept
{
    if (groove != DrumGroove::FollowStyle)
        return groove;
    switch (followed)
    {
    case ImprovStyle::Bebop:
    case ImprovStyle::Modal:
        return DrumGroove::Swing;
    case ImprovStyle::Ballad:
        return DrumGroove::JazzBrushes;
    case ImprovStyle::Blues:
        return DrumGroove::Shuffle;
    case ImprovStyle::Latin:
        return DrumGroove::Bossa;
    case ImprovStyle::Funk:
        return DrumGroove::Funk;
    case ImprovStyle::Pop:
        return DrumGroove::Pop;
    case ImprovStyle::Rock:
        return DrumGroove::Rock;
    case ImprovStyle::Cinematic:
        return DrumGroove::HalfTime;
    case ImprovStyle::LoFi:
        return DrumGroove::LoFi;
    case ImprovStyle::Ambient:
    case ImprovStyle::Classical:
        break;
    }
    return DrumGroove::AmbientPulse;
}

int GrooveLibrary::ticksPerBar(const Meter& meter) noexcept
{
    int eighths = 0;
    for (int group = 0; group < meter.groupCount(); ++group)
        eighths += meter.groupEighths(group);
    return eighths * kTicksPerEighth;
}

void GrooveLibrary::bar(DrumGroove groove, const Meter& meter, GrooveBar& output) noexcept
{
    output.clear();
    if (meter.kind() == MeterKind::FourFour)
        fourFour(groove, output);
    else
        generic(groove, meter, output);
}
}
