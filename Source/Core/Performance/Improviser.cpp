#include "Core/Performance/Improviser.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr double kDownbeatWeight = 1.0;
constexpr double kBeatWeight = 0.9;
constexpr double kOffbeatWeight = 0.7;
constexpr double kOtherWeight = 0.5;
constexpr double kHalfBeat = 0.5;
constexpr double kPositionEpsilon = 1.0e-6;

constexpr double kChordToneStrong = 1.0;
constexpr double kChordToneWeak = 0.5;
constexpr double kTensionStrong = 0.35;
constexpr double kTensionWeak = 0.4;
constexpr double kScaleToneStrong = 0.15;
constexpr double kScaleToneWeak = 0.6;
constexpr double kChromaticStrong = 0.0;
constexpr double kChromaticWeak = 0.25;
constexpr double kAvoidStrong = 0.05;
constexpr double kAvoidWeak = 0.5;

constexpr double kProximityScale = 4.0;
constexpr double kRepeatFactor = 0.3;
constexpr double kSameDirectionFactor = 1.4;
constexpr double kRecoveryFactor = 1.8;
constexpr int kLeapLimit = 5;
constexpr int kStepLimit = 2;
constexpr int kSemitone = 1;

constexpr double kVelocityFloor = 40.0;
constexpr double kVelocityRange = 80.0;
constexpr int kVelocitySpread = 8;
constexpr int kLowestVelocity = 1;
constexpr int kHighestVelocity = 127;
constexpr int kHighestMidiNote = 127;
constexpr int kNoNote = -1;
constexpr int kMaximumLookahead = 4096;
constexpr float kMaximumRest = 0.75f;

bool isMultipleOf(double value, double unit) noexcept
{
    const double ratio = value / unit;
    return std::abs(ratio - std::round(ratio)) < kPositionEpsilon;
}

bool inMask(unsigned mask, int note) noexcept
{
    return (mask >> pitchClassOf(note) & 1u) != 0;
}

int signOf(int value) noexcept
{
    return (value > 0) - (value < 0);
}

double proximity(int note, int previous) noexcept
{
    return std::exp(-std::abs(note - previous) / kProximityScale);
}
}

void Improviser::reset() noexcept
{
    memory = MelodicMemory{};
    resolutionPending = false;
    hasPlayedChord = false;
    hasCycle = false;
}

double Improviser::metricWeight(double beat) noexcept
{
    if (isMultipleOf(beat, kBeatsPerBar))
        return kDownbeatWeight;
    if (isMultipleOf(beat, 1.0))
        return kBeatWeight;
    if (isMultipleOf(beat - kHalfBeat, 1.0))
        return kOffbeatWeight;
    return kOtherWeight;
}

bool Improviser::isStrong(double beat) noexcept
{
    return metricWeight(beat) >= kBeatWeight;
}

bool Improviser::isResting(const ImprovSettings& settings, double beat) noexcept
{
    const float rest = std::clamp(settings.rest, 0.0f, kMaximumRest);
    if (rest <= 0.0f)
        return false;

    const double phraseLength = static_cast<double>(std::max(1, settings.phraseBars)) * kBeatsPerBar;
    const double position = beat - std::floor(beat / phraseLength) * phraseLength;
    return position >= (1.0 - static_cast<double>(rest)) * phraseLength - kPositionEpsilon;
}

int Improviser::thirdOf(const Chord& chord) noexcept
{
    return requiredTones(chord)[0];
}

double Improviser::noteWeight(const ImprovSettings& settings, const Chord& chord, int note, bool strong,
                              const MelodicMemory& history) noexcept
{
    const double tension = std::clamp(static_cast<double>(settings.tension), 0.0, 1.0);
    const double chromatic = std::clamp(static_cast<double>(settings.chromatic), 0.0, 1.0);
    double weight = 0.0;

    if (inMask(pitchClassMask(chord), note))
        weight = strong ? kChordToneStrong : kChordToneWeak;
    else if (inMask(tensionMask(chord), note))
        weight = (strong ? kTensionStrong : kTensionWeak) * tension;
    else if (inMask(scaleMask(chord), note))
        weight = strong ? kScaleToneStrong : kScaleToneWeak;
    else
        weight = (strong ? kChromaticStrong : kChromaticWeak) * chromatic;

    if (inMask(avoidMask(chord), note))
        weight *= strong ? kAvoidStrong : kAvoidWeak;

    if (!history.hasPreviousNote)
        return weight;

    const int motion = note - history.previousNote;
    weight *= proximity(note, history.previousNote);

    if (motion == 0)
        weight *= kRepeatFactor;

    if (history.hasPreviousInterval && motion != 0 && history.previousInterval != 0)
    {
        const bool sameDirection = signOf(motion) == signOf(history.previousInterval);
        if (sameDirection)
            weight *= kSameDirectionFactor;
        if (std::abs(history.previousInterval) > kLeapLimit && !sameDirection && std::abs(motion) <= kStepLimit)
            weight *= kRecoveryFactor;
    }

    return weight;
}

std::uint64_t Improviser::slotKey(const ImprovSettings& settings, const Grid& grid, std::int64_t index,
                                  const ImprovContext& context) noexcept
{
    const std::int64_t cycleFirstSlot = std::llround(context.cycleStart / grid.stepLength());
    const std::int64_t cycleKey = settings.seedLock ? 0 : context.cycle;
    return Random::mix(settings.seed, static_cast<std::uint64_t>(cycleKey),
                       static_cast<std::uint64_t>(index - cycleFirstSlot));
}

bool Improviser::decides(const ImprovSettings& settings, const Grid& grid, std::int64_t index,
                         const ImprovContext& context) noexcept
{
    const double beat = static_cast<double>(index) * grid.stepLength();
    if (isResting(settings, beat))
        return false;

    const double density = std::clamp(static_cast<double>(settings.density), 0.0, 1.0);
    Random random{slotKey(settings, grid, index, context)};
    return static_cast<double>(random.nextFloat()) < density * metricWeight(beat);
}

bool Improviser::isLastPlayedBeforeChange(const ImprovSettings& settings, const Grid& grid, std::int64_t index,
                                          const ImprovContext& context) noexcept
{
    if (!std::isfinite(context.chordEnd))
        return false;

    for (std::int64_t later = index + 1; later <= index + kMaximumLookahead; ++later)
    {
        if (grid.stepTime(later) >= context.chordEnd)
            return true;
        if (decides(settings, grid, later, context))
            return false;
    }
    return false;
}

Improviser::SlotNote Improviser::playSlot(const ImprovSettings& settings, const Grid& grid, const GridStep& step,
                                          const ImprovContext& context) noexcept
{
    if (!hasCycle || context.cycle != memoryCycle)
    {
        reset();
        hasCycle = true;
        memoryCycle = context.cycle;
    }

    if (!decides(settings, grid, step.index, context))
        return {kNoNote, 0};

    Random random{slotKey(settings, grid, step.index, context)};
    random.nextFloat();

    const double beat = static_cast<double>(step.index) * grid.stepLength();
    const bool strong = isStrong(beat);
    const bool lastBeforeChange = settings.approach && isLastPlayedBeforeChange(settings, grid, step.index, context);
    const int note = chooseNote(settings, context, strong, lastBeforeChange, random);
    if (note == kNoNote)
        return {kNoNote, 0};

    const int variation = random.nextInt(2 * kVelocitySpread + 1) - kVelocitySpread;
    const auto velocity = static_cast<int>(std::lround(kVelocityFloor + kVelocityRange * metricWeight(beat))) + variation;

    resolutionPending = !lastBeforeChange && !inMask(scaleMask(context.current), note);
    remember(note, context.current);

    return {note, static_cast<std::uint8_t>(std::clamp(velocity, kLowestVelocity, kHighestVelocity))};
}

int Improviser::chooseNote(const ImprovSettings& settings, const ImprovContext& context, bool strong,
                           bool lastBeforeChange, Random& random) noexcept
{
    const int low = std::clamp(settings.low, 0, kHighestMidiNote);
    const int high = std::clamp(settings.high, low, kHighestMidiNote);

    MelodicMemory history = memory;
    if (!history.hasPreviousNote)
    {
        history.previousNote = (low + high) / 2;
        history.hasPreviousNote = true;
    }

    const auto clearWeights = [&] {
        for (int note = low; note <= high; ++note)
            weights[static_cast<std::size_t>(note)] = 0.0;
    };

    if (lastBeforeChange)
    {
        const int target = thirdOf(context.next);
        clearWeights();
        for (int note = low; note <= high; ++note)
            if (pitchClassOf(note - target) == kSemitone || pitchClassOf(target - note) == kSemitone)
                weights[static_cast<std::size_t>(note)] = proximity(note, history.previousNote);

        const int approach = sampleWeighted(low, high, random);
        if (approach != kNoNote)
            return approach;
    }

    const bool chordChanged = settings.approach && hasPlayedChord && !(lastPlayedChord == context.current);
    if (chordChanged)
    {
        const int third = thirdOf(context.current);
        int nearest = kNoNote;
        for (int note = low; note <= high; ++note)
        {
            if (pitchClassOf(note) != third)
                continue;
            if (nearest == kNoNote || std::abs(note - history.previousNote) < std::abs(nearest - history.previousNote))
                nearest = note;
        }
        if (nearest != kNoNote)
            return nearest;
    }

    if (resolutionPending)
    {
        const unsigned resolving = scaleMask(context.current) | pitchClassMask(context.current);
        clearWeights();
        for (const int note : {history.previousNote - kSemitone, history.previousNote + kSemitone})
            if (note >= low && note <= high && inMask(resolving, note))
                weights[static_cast<std::size_t>(note)] =
                    std::max(noteWeight(settings, context.current, note, strong, history), kPositionEpsilon);

        const int resolution = sampleWeighted(low, high, random);
        if (resolution != kNoNote)
            return resolution;
    }

    for (int note = low; note <= high; ++note)
        weights[static_cast<std::size_t>(note)] = noteWeight(settings, context.current, note, strong, history);

    const int sampled = sampleWeighted(low, high, random);
    if (sampled != kNoNote)
        return sampled;

    int nearest = kNoNote;
    for (int note = low; note <= high; ++note)
        if (inMask(pitchClassMask(context.current), note) &&
            (nearest == kNoNote || std::abs(note - history.previousNote) < std::abs(nearest - history.previousNote)))
            nearest = note;
    return nearest;
}

int Improviser::sampleWeighted(int low, int high, Random& random) noexcept
{
    double total = 0.0;
    for (int note = low; note <= high; ++note)
        total += weights[static_cast<std::size_t>(note)];

    if (total <= 0.0)
        return kNoNote;

    const double threshold = static_cast<double>(random.nextFloat()) * total;
    double accumulated = 0.0;
    int chosen = kNoNote;

    for (int note = low; note <= high; ++note)
    {
        const double weight = weights[static_cast<std::size_t>(note)];
        if (weight <= 0.0)
            continue;
        chosen = note;
        accumulated += weight;
        if (threshold < accumulated)
            break;
    }

    return chosen;
}

void Improviser::remember(int note, const Chord& chord) noexcept
{
    if (memory.hasPreviousNote)
    {
        memory.previousInterval = note - memory.previousNote;
        memory.hasPreviousInterval = true;
    }

    memory.previousNote = note;
    memory.hasPreviousNote = true;
    lastPlayedChord = chord;
    hasPlayedChord = true;
}
}
