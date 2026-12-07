#include "Core/Improv/LineGenerator.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace arpe
{
namespace
{
constexpr int kLeapThreshold = 5;
constexpr int kStepLimit = 2;
constexpr double kOffScaleCost = 1.5;
constexpr double kBaseTensionScale = 1.5;
constexpr double kBeamPruning = 8.0;
constexpr double kResolutionArrivalReward = 2.0;
constexpr double kTensionBudgetBase = 0.25;
constexpr double kTensionBudgetRange = 0.5;
constexpr double kTensionLoad = 1.0;
constexpr double kBlueTensionLoad = 0.75;
constexpr double kChromaticTensionLoad = 1.5;
constexpr double kPassingTensionLoad = 0.2;
constexpr double kWeakMetricFactor = 0.5;
constexpr float kUnreached = 1.0e18f;

int signOf(int value) noexcept
{
    return (value > 0) - (value < 0);
}

bool continuesLeap(int previousInterval, int move) noexcept
{
    return std::abs(move) > kLeapThreshold && signOf(move) == signOf(previousInterval);
}

bool recovers(int previousInterval, int move) noexcept
{
    const int size = std::abs(move);
    return size >= 1 && size <= kStepLimit && signOf(move) == -signOf(previousInterval);
}

double tensionLoad(NoteClass noteClass) noexcept
{
    switch (noteClass)
    {
    case NoteClass::Tension:
        return kTensionLoad;
    case NoteClass::Blue:
        return kBlueTensionLoad;
    case NoteClass::Chromatic:
        return kChromaticTensionLoad;
    case NoteClass::Passing:
        return kPassingTensionLoad;
    case NoteClass::ChordTone:
    case NoteClass::GuideTone:
    case NoteClass::Avoid:
        break;
    }
    return 0.0;
}
}

double LineGenerator::intervalCost(int distance) noexcept
{
    if (distance <= 2)
        return 0.0;
    if (distance <= 4)
        return 0.3;
    if (distance <= 7)
        return 0.8;
    return 1.6;
}

double LineGenerator::categoryCost(NoteClass noteClass, bool strong) noexcept
{
    if (strong)
    {
        switch (noteClass)
        {
        case NoteClass::ChordTone:
            return 0.0;
        case NoteClass::GuideTone:
            return -0.3;
        case NoteClass::Tension:
            return 0.6;
        case NoteClass::Passing:
            return 1.2;
        case NoteClass::Blue:
            return 0.8;
        case NoteClass::Chromatic:
            return 3.0;
        case NoteClass::Avoid:
            break;
        }
        return kForbidden;
    }

    switch (noteClass)
    {
    case NoteClass::ChordTone:
    case NoteClass::GuideTone:
        return 0.3;
    case NoteClass::Tension:
        return 0.4;
    case NoteClass::Passing:
        return 0.2;
    case NoteClass::Blue:
        return 0.4;
    case NoteClass::Chromatic:
        return 0.9;
    case NoteClass::Avoid:
        break;
    }
    return 1.5;
}

bool LineGenerator::generate(const LineParameters& parameters, const LineContext& context, const LineStep* steps,
                             int count, Random& random, int* output) noexcept
{
    if (count <= 0)
        return true;
    if (count > kMaxLineSteps)
        return false;

    const int widest = parameters.octaveLeaps ? kOctaveInterval : kMaximumInterval;
    const int maxInterval = parameters.leaps <= 0.0 ? kStepLimitWithoutLeaps : widest;
    const double leaps = std::clamp(parameters.leaps, 0.0, 1.0);
    const double tension = std::clamp(parameters.tension, 0.0, 1.0);
    const double tensionScale = (kBaseTensionScale - tension) * parameters.costScale;
    const bool chromaticAllowed = parameters.chromaticFactor > 0.0;
    const double chromaticScale =
        chromaticAllowed
            ? (kBaseTensionScale - std::clamp(parameters.chromatic, 0.0, 1.0)) * parameters.costScale / parameters.chromaticFactor
            : 0.0;
    const double repeatCost = parameters.repeatedNotes ? 0.0 : kRepeatCost;

    std::array<double, kOctaveInterval + 1> moveCosts{};
    moveCosts[0] = repeatCost;
    for (int distance = 1; distance <= kOctaveInterval; ++distance)
    {
        const double base = distance == kFourthInterval ? intervalCost(distance) - parameters.fourthReward
                                                        : intervalCost(distance);
        moveCosts[static_cast<std::size_t>(distance)] =
            distance > kLeapThreshold ? base * (1.0 - leaps) - kLeapReward * leaps : base;
    }
    const auto moveCost = [&](int distance) { return moveCosts[static_cast<std::size_t>(distance)]; };
    std::array<double, kPitchSlots> pitchCosts{};

    Node virtualNode;
    virtualNode.pitch = static_cast<std::uint8_t>(std::clamp(context.startPitch, 0, 127));
    virtualNode.interval = static_cast<std::int8_t>(std::clamp(context.startInterval, -127, 127));
    virtualNode.chromatic = context.startChromatic;

    for (int step = 0; step < count; ++step)
    {
        const LineStep& current = steps[step];
        if (current.fixedPitch >= 0 &&
            (current.fixedPitch < parameters.low || current.fixedPitch > parameters.high))
        {
            beamSize[static_cast<std::size_t>(step)] = 0;
            return false;
        }
        std::array<double, kPitchClasses> categoryCosts{};
        for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
        {
            const NoteClass noteClass = (*current.classes)[static_cast<std::size_t>(pitchClass)];
            double cost = categoryCost(noteClass, current.strong);
            if (current.strong)
                cost *= parameters.weights.metricalPlacement;
            if (parameters.strict &&
                (noteClass == NoteClass::Avoid || noteClass == NoteClass::Chromatic || noteClass == NoteClass::Blue))
                cost = kForbidden;
            if ((current.hardMask >> pitchClass & 1u) == 0)
                cost = kForbidden;
            if (noteClass == NoteClass::Tension)
                cost *= tensionScale;
            if (noteClass == NoteClass::Chromatic)
                cost = chromaticAllowed ? cost * chromaticScale : kForbidden;
            const bool outside = noteClass == NoteClass::Passing || noteClass == NoteClass::Tension ||
                                 noteClass == NoteClass::Chromatic;
            if (current.preferredMask != 0 && outside && (current.preferredMask >> pitchClass & 1u) == 0)
                cost += kOffScaleCost;
            if (cost < kForbidden && (current.favouredMask >> pitchClass & 1u) != 0)
                cost -= parameters.favouredReward;
            if (cost < kForbidden && (current.functionToneMask >> pitchClass & 1u) != 0)
                cost -= parameters.weights.harmonicFunction;
            if (cost < kForbidden && (current.chordArrivalMask >> pitchClass & 1u) != 0)
                cost -= parameters.weights.chordGuideArrival;
            categoryCosts[static_cast<std::size_t>(pitchClass)] = cost;
        }
        for (int pitch = parameters.low; pitch <= parameters.high; ++pitch)
        {
            const double category = categoryCosts[static_cast<std::size_t>(pitch % kPitchClasses)];
            pitchCosts[static_cast<std::size_t>(pitch)] =
                category >= kForbidden ? kForbidden
                                       : category + kContourCost * parameters.weights.contour *
                                                        std::abs(static_cast<double>(pitch) - current.desired) +
                                             parameters.weights.registerPosition *
                                                 std::abs(static_cast<double>(pitch) - current.registerCentre) +
                                             (current.motifPitch >= 0
                                                  ? parameters.weights.motifRelationship *
                                                        std::abs(pitch - current.motifPitch)
                                                  : 0.0);
        }

        std::array<float, kPitchSlots> bestCost;
        std::array<float, kPitchSlots> bestTension{};
        std::array<std::uint8_t, kPitchSlots> bestParent{};
        std::array<std::int8_t, kPitchSlots> bestInterval{};
        std::array<std::uint8_t, kPitchSlots> touched{};
        bestCost.fill(kUnreached);
        int touchedCount = 0;

        const int parentCount = step == 0 ? 1 : beamSize[static_cast<std::size_t>(step) - 1];
        double cutoff = kUnreached;
        if (step > 0)
            cutoff = static_cast<double>(beam[static_cast<std::size_t>(step) - 1][0].cost) + kBeamPruning;

        for (int index = 0; index < parentCount; ++index)
        {
            const Node& parent = step == 0 ? virtualNode : beam[static_cast<std::size_t>(step) - 1][static_cast<std::size_t>(index)];
            if (static_cast<double>(parent.cost) > cutoff)
                continue;

            const int reach = parent.chromatic ? 1 : maxInterval;
            const int from = current.fixedPitch >= 0
                                 ? current.fixedPitch
                                 : std::max(parameters.low, parent.pitch - reach);
            const int to = current.fixedPitch >= 0
                               ? current.fixedPitch
                               : std::min(parameters.high, parent.pitch + reach);
            const bool afterLeap = std::abs(parent.interval) > kLeapThreshold;
            const double parentCost = static_cast<double>(parent.cost);
            for (int pitch = from; pitch <= to; ++pitch)
            {
                const int move = pitch - parent.pitch;
                const int distance = std::abs(move);
                if (distance > maxInterval)
                    continue;
                if (parent.chromatic && distance != 1)
                    continue;

                double cost = pitchCosts[static_cast<std::size_t>(pitch)];
                if (cost >= kForbidden)
                    continue;

                const double usedTension =
                    static_cast<double>(parent.tensionUsed) +
                    tensionLoad((*current.classes)[static_cast<std::size_t>(pitch % kPitchClasses)]);
                const double tensionAllowance =
                    (kTensionBudgetBase + kTensionBudgetRange * tension) * static_cast<double>(step + 1);
                cost += parentCost + moveCost(distance) * parameters.weights.voiceLeading +
                        std::max(0.0, usedTension - tensionAllowance) * parameters.weights.tensionBudget;
                if (distance == 1 && (current.resolutionArrivalMask >> pitchClassOf(pitch) & 1u) != 0)
                    cost -= kResolutionArrivalReward * parameters.weights.resolution;
                if (afterLeap && !recovers(parent.interval, move))
                    cost += (kRecoveryCost + (continuesLeap(parent.interval, move) ? kChainedLeapCost : 0.0)) *
                            parameters.weights.voiceLeading;

                const auto slot = static_cast<std::size_t>(pitch);
                if (bestCost[slot] >= kUnreached)
                    touched[static_cast<std::size_t>(touchedCount++)] = static_cast<std::uint8_t>(pitch);
                if (static_cast<float>(cost) < bestCost[slot])
                {
                    bestCost[slot] = static_cast<float>(cost);
                    bestTension[slot] = static_cast<float>(usedTension);
                    bestParent[slot] = static_cast<std::uint8_t>(index);
                    bestInterval[slot] = static_cast<std::int8_t>(move);
                }
            }
        }

        auto& layer = beam[static_cast<std::size_t>(step)];
        int size = 0;
        for (int index = 0; index < touchedCount; ++index)
        {
            const auto pitch = touched[static_cast<std::size_t>(index)];
            const float cost = bestCost[pitch];
            if (size == kBeamWidth && cost >= layer[kBeamWidth - 1].cost)
                continue;

            int position = size == kBeamWidth ? kBeamWidth - 1 : size;
            while (position > 0 && layer[static_cast<std::size_t>(position) - 1].cost > cost)
            {
                layer[static_cast<std::size_t>(position)] = layer[static_cast<std::size_t>(position) - 1];
                --position;
            }
            Node& node = layer[static_cast<std::size_t>(position)];
            node.cost = cost;
            node.pitch = pitch;
            node.parent = bestParent[pitch];
            node.interval = bestInterval[pitch];
            node.tensionUsed = bestTension[pitch];
            node.chromatic = (*current.classes)[static_cast<std::size_t>(pitch % kPitchClasses)] == NoteClass::Chromatic;
            if (size < kBeamWidth)
                ++size;
        }
        beamSize[static_cast<std::size_t>(step)] = size;
        if (size == 0)
            return false;
    }

    struct Finish
    {
        double cost;
        int index;
    };
    std::array<Finish, kBestPaths> best{};
    int bestCount = 0;
    const auto& last = beam[static_cast<std::size_t>(count) - 1];
    for (int index = 0; index < beamSize[static_cast<std::size_t>(count) - 1]; ++index)
    {
        const Node& node = last[static_cast<std::size_t>(index)];
        double cost = static_cast<double>(node.cost);
        if (context.endPitch >= 0)
        {
            const int move = context.endPitch - node.pitch;
            if ((node.chromatic && std::abs(move) != 1) || std::abs(move) > maxInterval)
                continue;
            cost += moveCost(std::abs(move));
            if (std::abs(node.interval) > kLeapThreshold && !recovers(node.interval, move))
                cost += kRecoveryCost + (continuesLeap(node.interval, move) ? kChainedLeapCost : 0.0);
        }

        int position = bestCount < kBestPaths ? bestCount : kBestPaths - 1;
        if (bestCount == kBestPaths && cost >= best[kBestPaths - 1].cost)
            continue;
        while (position > 0 && best[static_cast<std::size_t>(position) - 1].cost > cost)
        {
            best[static_cast<std::size_t>(position)] = best[static_cast<std::size_t>(position) - 1];
            --position;
        }
        best[static_cast<std::size_t>(position)] = Finish{cost, index};
        bestCount = std::min(bestCount + 1, kBestPaths);
    }
    if (bestCount == 0)
        return false;

    const double temperature = kTemperatureBase + kTemperatureRange * std::clamp(parameters.creativity, 0.0, 1.0);
    std::array<double, kBestPaths> weights{};
    double total = 0.0;
    for (int index = 0; index < bestCount; ++index)
    {
        weights[static_cast<std::size_t>(index)] = std::exp(-(best[static_cast<std::size_t>(index)].cost - best[0].cost) / temperature);
        total += weights[static_cast<std::size_t>(index)];
    }
    const double threshold = static_cast<double>(random.nextFloat()) * total;
    double accumulated = 0.0;
    int chosen = bestCount - 1;
    for (int index = 0; index < bestCount; ++index)
    {
        accumulated += weights[static_cast<std::size_t>(index)];
        if (threshold < accumulated)
        {
            chosen = index;
            break;
        }
    }

    int node = best[static_cast<std::size_t>(chosen)].index;
    for (int step = count - 1; step >= 0; --step)
    {
        const Node& selected = beam[static_cast<std::size_t>(step)][static_cast<std::size_t>(node)];
        output[step] = selected.pitch;
        node = selected.parent;
    }
    return true;
}
}
