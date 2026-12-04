#include "Core/Improv/RhythmVocabulary.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numeric>

#include "Core/Random.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
namespace
{
using namespace RhythmStyleBit;

constexpr int kAccentFlag = 1;
constexpr int kTieFlag = 2;
constexpr int kBeatTicks = kTicksPerBeat;
constexpr int kEighthTicks = kTicksPerBeat / 2;
constexpr int kHalfTicksPerBeat = 2 * kTicksPerBeat;
constexpr double kNoDensityLoss = 0.0;

constexpr std::uint16_t kSmooth = swing | ballad | pop | modal | ambient;
constexpr std::uint16_t kTriplet = swing | bebop | ballad | pop;
constexpr std::uint16_t kBusy = bebop | latin | funk | pop | modal;
constexpr std::uint16_t kSyncopated = swing | bebop | latin | funk | pop;
constexpr std::uint16_t kAnticipation = swing | bebop | latin | funk | pop | ballad;

struct OnsetSpec
{
    int tick;
    int duration;
    int flags = 0;
};

constexpr double beatWeightOf(int tick) noexcept
{
    if (tick % kBeatTicks == 0)
        return Meter::kBeatWeight;
    return tick % kEighthTicks == 0 ? Meter::kEighthWeight : Meter::kOtherWeight;
}

constexpr RhythmCell makeCell(int span, std::uint16_t styles, std::initializer_list<OnsetSpec> list) noexcept
{
    RhythmCell cell;
    cell.span = static_cast<std::uint8_t>(span);
    cell.styleMask = styles;

    int finest = kBeatTicks;
    double syncopation = 0.0;
    for (const OnsetSpec& spec : list)
    {
        cell.onsets[cell.onsetCount++] = RhythmOnset{static_cast<std::uint8_t>(spec.tick),
                                                     static_cast<std::uint8_t>(spec.duration),
                                                     (spec.flags & kAccentFlag) != 0, (spec.flags & kTieFlag) != 0};
        finest = std::gcd(std::gcd(finest, spec.tick), spec.duration);
        syncopation += 1.0 - beatWeightOf(spec.tick);
    }

    cell.density = static_cast<float>(cell.onsetCount) / static_cast<float>(span);
    cell.syncopation = static_cast<float>(syncopation);
    cell.subdivision = static_cast<std::uint8_t>(finest);
    return cell;
}

constexpr int kA = kAccentFlag;
constexpr int kT = kTieFlag;

inline constexpr std::array<RhythmCell, 51> kCells{{
    makeCell(1, all, {{0, 12, kA}}),
    makeCell(1, all, {}),
    makeCell(1, all, {{0, 6, kA}, {6, 6}}),
    makeCell(1, kSyncopated | ballad, {{6, 6}}),
    makeCell(1, kBusy, {{0, 3, kA}, {3, 3}, {6, 3}, {9, 3}}),
    makeCell(1, kBusy | swing, {{0, 6, kA}, {6, 3}, {9, 3}}),
    makeCell(1, kBusy | swing, {{0, 3, kA}, {3, 3}, {6, 6}}),
    makeCell(1, kSyncopated, {{0, 3, kA}, {3, 6}, {9, 3}}),
    makeCell(1, kSyncopated | kSmooth, {{0, 9, kA}, {9, 3}}),
    makeCell(1, kTriplet, {{0, 4, kA}, {4, 4}, {8, 4}}),
    makeCell(1, kTriplet, {{0, 4, kA}, {8, 4}}),
    makeCell(1, kBusy, {{3, 3}, {6, 3}, {9, 3}}),
    makeCell(1, kSyncopated, {{0, 3, kA}, {3, 9}}),
    makeCell(1, kSyncopated | kSmooth, {{0, 6, kA}, {6, 3}}),
    makeCell(1, latin | funk | pop, {{3, 3}, {9, 3}}),
    makeCell(1, kTriplet, {{0, 4, kA}, {4, 4}}),
    makeCell(1, kTriplet, {{4, 4}, {8, 4}}),
    makeCell(1, latin | funk | pop, {{6, 3}, {9, 3}}),
    makeCell(1, kAnticipation, {{6, 6, kT}}),
    makeCell(1, kSyncopated, {{3, 6}, {9, 3}}),
    makeCell(1, latin | funk | pop, {{3, 6}}),
    makeCell(1, kBusy | modal, {{0, 3, kA}}),
    makeCell(1, kSmooth | latin, {{0, 9, kA}}),
    makeCell(1, kTriplet, {{8, 4, kT}}),
    makeCell(2, kSmooth | ballad, {{0, 24, kA}}),
    makeCell(2, kTriplet, {{0, 8, kA}, {8, 8}, {16, 8}}),
    makeCell(2, kSyncopated | kSmooth, {{0, 18, kA}, {18, 6}}),
    makeCell(2, kAnticipation, {{0, 6, kA}, {6, 18, kT}}),
    makeCell(2, swing | latin | funk, {{0, 12, kA}, {18, 6}}),
    makeCell(2, all, {{0, 6, kA}, {6, 12}, {18, 6}}),
    makeCell(2, swing | bebop | pop, {{0, 6, kA}, {6, 6}, {12, 6}, {18, 6}}),
    makeCell(2, kTriplet | bebop, {{0, 4, kA}, {4, 4}, {8, 4}, {12, 4}, {16, 4}, {20, 4}}),
    makeCell(2, bebop | funk | pop,
             {{0, 3, kA}, {3, 3}, {6, 3}, {9, 3}, {12, 3}, {15, 3}, {18, 3}, {21, 3}}),
    makeCell(2, all, {{0, 12, kA}, {12, 6}, {18, 6}}),
    makeCell(2, all, {{0, 6, kA}, {6, 6}, {12, 12}}),
    makeCell(2, kSmooth | ballad, {{12, 12}}),
    makeCell(2, kSyncopated, {{6, 12}, {18, 6}}),
    makeCell(2, latin | funk | pop, {{0, 9, kA}, {9, 9}, {18, 6}}),
    makeCell(2, kSyncopated, {{6, 6}, {12, 6}, {18, 6}}),
    makeCell(2, kTriplet, {{0, 4, kA}, {4, 4}, {8, 4}, {12, 12}}),
    makeCell(2, kTriplet, {{0, 12, kA}, {12, 4}, {16, 4}, {20, 4}}),
    makeCell(2, kBusy | swing, {{0, 3, kA}, {3, 3}, {6, 3}, {9, 3}, {12, 12}}),
    makeCell(2, kAnticipation, {{18, 6, kT}}),
    makeCell(2, kAnticipation, {{0, 12, kA}, {18, 6, kT}}),
    makeCell(2, kSmooth | ballad | ambient, {}),
    makeCell(2, latin | funk | pop, {{3, 3}, {9, 3}, {15, 3}, {21, 3}}),
    makeCell(2, kSyncopated, {{3, 6}, {9, 3}, {15, 6}, {21, 3}}),
    makeCell(1, funk | pop, {{3, 3}, {6, 3}}),
    makeCell(2, kSyncopated, {{6, 6}, {15, 3}, {18, 3}, {21, 3}}),
    makeCell(2, latin | funk | pop, {{3, 3}, {6, 3}, {9, 3}, {15, 3}, {18, 3}, {21, 3}}),
    makeCell(2, latin | funk | pop, {{0, 3, kA}, {3, 3}, {9, 3}, {12, 3, kA}, {15, 3}, {21, 3}}),
}};

static_assert(kCells.size() >= 40);

double styleWeightOf(const RhythmCell& cell, const RhythmStyle& style) noexcept
{
    double best = 0.0;
    for (int bit = 0; bit < kMaxRhythmStyles; ++bit)
    {
        const auto mask = static_cast<std::uint16_t>(1u << bit);
        if ((cell.styleMask & style.allowedMask & mask) != 0)
            best = std::max(best, static_cast<double>(style.weights[static_cast<std::size_t>(bit)]));
    }
    return best;
}

int countMissingOnsets(const RhythmCell& smaller, const RhythmCell& larger) noexcept
{
    int missing = 0;
    for (int index = 0; index < smaller.onsetCount; ++index)
    {
        const int tick = smaller.onsets[static_cast<std::size_t>(index)].tick;
        const auto* begin = larger.onsets.data();
        const bool found = std::any_of(begin, begin + larger.onsetCount,
                                       [tick](const RhythmOnset& onset) { return onset.tick == tick; });
        missing += found ? 0 : 1;
    }
    return missing;
}
}

int RhythmVocabulary::cellCount() noexcept
{
    return static_cast<int>(kCells.size());
}

const RhythmCell& RhythmVocabulary::cell(int index) noexcept
{
    return kCells[static_cast<std::size_t>(std::clamp(index, 0, cellCount() - 1))];
}

bool RhythmVocabulary::fitsRate(const RhythmCell& candidate, GridRate rate) noexcept
{
    const auto gridHalfTicks = static_cast<int>(std::lround(beatsPerStep(rate) * kHalfTicksPerBeat));
    if (gridHalfTicks <= 0)
        return true;

    for (int index = 0; index < candidate.onsetCount; ++index)
        if ((candidate.onsets[static_cast<std::size_t>(index)].tick * 2) % gridHalfTicks != 0)
            return false;
    return true;
}

bool RhythmVocabulary::isContinuation(const RhythmCell& previous, const RhythmCell& candidate, int previousIndex,
                                      int candidateIndex) noexcept
{
    if (previousIndex == candidateIndex)
        return true;
    if (previous.span != candidate.span || previous.onsetCount == candidate.onsetCount)
        return false;

    const RhythmCell& larger = previous.onsetCount > candidate.onsetCount ? previous : candidate;
    const RhythmCell& smaller = previous.onsetCount > candidate.onsetCount ? candidate : previous;
    return larger.onsetCount - smaller.onsetCount == 1 && countMissingOnsets(smaller, larger) == 0;
}

double RhythmVocabulary::targetDensity(double densityFraction, double intensityFactor, double contourFactor) noexcept
{
    return std::clamp(densityFraction, 0.0, 1.0) * kMaximumOnsetsPerBeat * intensityFactor * contourFactor;
}

double RhythmVocabulary::syncopationTarget(double syncopationFraction, double density) noexcept
{
    const double perOnset =
        kMinimumSyncopationPerOnset + std::clamp(syncopationFraction, 0.0, 1.0) * kSyncopationPerOnsetRange;
    return perOnset * std::max(density, 0.0);
}

int RhythmVocabulary::choose(const RhythmRequest& request) noexcept
{
    std::array<double, kCells.size()> weights{};
    double total = 0.0;
    const bool hasPrevious = request.previousCell >= 0 && request.previousCell < cellCount();
    const double continuity =
        kContinuityBase + kContinuityRange * (1.0 - static_cast<double>(std::clamp(request.variety, 0.0f, 1.0f)));

    for (int index = 0; index < cellCount(); ++index)
    {
        const RhythmCell& candidate = kCells[static_cast<std::size_t>(index)];
        if (!fitsRate(candidate, request.rate))
            continue;

        const double style = styleWeightOf(candidate, request.style);
        if (style <= 0.0)
            continue;

        double weight = style * std::exp(-std::abs(static_cast<double>(candidate.density) - request.density) /
                                         kDensityScale) *
                        std::exp(-std::abs(static_cast<double>(candidate.syncopation) - request.syncopation) /
                                 kSyncopationScale);
        if (hasPrevious && isContinuation(kCells[static_cast<std::size_t>(request.previousCell)], candidate,
                                          request.previousCell, index))
            weight *= continuity;

        weights[static_cast<std::size_t>(index)] = weight;
        total += weight;
    }

    if (total <= kNoDensityLoss)
        return kRestCell;

    Random random{Random::mix(request.seed, static_cast<std::uint64_t>(request.phraseIndex),
                              static_cast<std::uint64_t>(request.beatIndex))};
    const double threshold = static_cast<double>(random.nextFloat()) * total;
    double accumulated = 0.0;
    int chosen = kRestCell;
    for (int index = 0; index < cellCount(); ++index)
    {
        const double weight = weights[static_cast<std::size_t>(index)];
        if (weight <= 0.0)
            continue;
        chosen = index;
        accumulated += weight;
        if (threshold < accumulated)
            break;
    }
    return chosen;
}

void RhythmSequencer::begin() noexcept
{
    beats = 0.0;
    onsets = 0.0;
    previous = -1;
}

int RhythmSequencer::next(RhythmRequest request) noexcept
{
    const double target = request.density;
    request.density = std::clamp(target + kCorrectionGain * (target * beats - onsets), 0.0, kMaximumTarget);
    request.previousCell = previous;

    const int chosen = RhythmVocabulary::choose(request);
    const RhythmCell& cell = RhythmVocabulary::cell(chosen);
    beats += cell.span;
    onsets += cell.onsetCount;
    previous = chosen;
    return chosen;
}
}