#include "Core/Theory/Meter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace arpe
{
namespace
{
constexpr double kEighthsPerQuarter = 2.0;
constexpr double kPositionEpsilon = 1.0e-6;
constexpr int kEighthsPerBeat = 2;

struct MeterDefinition
{
    int numerator;
    int denominator;
    int groupCount;
    std::array<int, Meter::kMaxGroups> groups;
};

constexpr std::array<MeterDefinition, kMeterCount> kDefinitions{{
    {2, 4, 2, {2, 2, 0, 0}},
    {3, 4, 3, {2, 2, 2, 0}},
    {4, 4, 4, {2, 2, 2, 2}},
    {5, 4, 2, {6, 4, 0, 0}},
    {6, 8, 2, {3, 3, 0, 0}},
    {7, 8, 3, {2, 2, 3, 0}},
    {9, 8, 3, {3, 3, 3, 0}},
    {12, 8, 4, {3, 3, 3, 3}},
}};

const MeterDefinition& definitionOf(MeterKind kind) noexcept
{
    return kDefinitions[static_cast<std::size_t>(kind)];
}

int totalEighths(const MeterDefinition& definition) noexcept
{
    int total = 0;
    for (int group = 0; group < definition.groupCount; ++group)
        total += definition.groups[static_cast<std::size_t>(group)];
    return total;
}

bool startsGroup(const MeterDefinition& definition, int eighth) noexcept
{
    int start = 0;
    for (int group = 0; group < definition.groupCount; ++group)
    {
        if (start == eighth)
            return true;
        start += definition.groups[static_cast<std::size_t>(group)];
    }
    return false;
}
}

Meter::Meter() noexcept : meterKind(MeterKind::FourFour)
{
}

Meter::Meter(MeterKind kind) noexcept : meterKind(kind)
{
}

std::optional<Meter> Meter::fromTimeSignature(int numerator, int denominator) noexcept
{
    for (std::size_t index = 0; index < kDefinitions.size(); ++index)
        if (kDefinitions[index].numerator == numerator && kDefinitions[index].denominator == denominator)
            return Meter{static_cast<MeterKind>(index)};
    return std::nullopt;
}

int Meter::numerator() const noexcept
{
    return definitionOf(meterKind).numerator;
}

int Meter::denominator() const noexcept
{
    return definitionOf(meterKind).denominator;
}

double Meter::beatsPerBar() const noexcept
{
    return static_cast<double>(totalEighths(definitionOf(meterKind))) / kEighthsPerQuarter;
}

int Meter::groupCount() const noexcept
{
    return definitionOf(meterKind).groupCount;
}

int Meter::groupEighths(int group) const noexcept
{
    const auto& definition = definitionOf(meterKind);
    if (group < 0 || group >= definition.groupCount)
        return 0;
    return definition.groups[static_cast<std::size_t>(group)];
}

std::int64_t Meter::barIndex(double ppq) const noexcept
{
    return static_cast<std::int64_t>(std::floor((ppq + kPositionEpsilon) / beatsPerBar()));
}

double Meter::barStart(std::int64_t bar) const noexcept
{
    return static_cast<double>(bar) * beatsPerBar();
}

double Meter::positionInBar(double ppq) const noexcept
{
    return std::max(0.0, ppq - barStart(barIndex(ppq)));
}

double Meter::metricWeight(double ppq) const noexcept
{
    const double eighths = positionInBar(ppq) * kEighthsPerQuarter;
    const double nearest = std::round(eighths);
    if (std::abs(eighths - nearest) > kPositionEpsilon)
        return kOtherWeight;

    const auto eighth = static_cast<int>(nearest);
    if (eighth == 0)
        return kDownbeatWeight;
    if (startsGroup(definitionOf(meterKind), eighth))
        return kGroupWeight;
    return eighth % kEighthsPerBeat == 0 ? kBeatWeight : kEighthWeight;
}
}
