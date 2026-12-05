#include "Core/Harmony/VoiceLeader.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kLeapThreshold = 7;
constexpr float kHalf = 0.5f;
constexpr float kLeapPenaltyFactor = 2.0f;
constexpr float kCommonToneReward = -3.0f;
constexpr float kSeventhResolutionReward = -4.0f;
constexpr float kLeadingToneReward = -4.0f;
constexpr float kAlteredTensionReward = -2.0f;
constexpr float kParallelPerfectPenalty = 6.0f;
constexpr float kWideGapPenalty = 2.0f;
constexpr int kWideGapLimit = 12;
constexpr int kHalfStepUp = 1;
constexpr int kHalfStepDown = -1;
constexpr int kWholeStepDown = -2;
constexpr int kPerfectFifthClass = 7;
constexpr int kOctaveClass = 0;
constexpr std::array<int, 4> kAlteredIntervals{1, 3, 6, 8};
constexpr int kLowestMidiNote = 0;
constexpr int kHighestMidiNote = 127;
constexpr float kMinimumTemperature = 0.01f;
constexpr float kCostTolerance = 1.0e-3f;
constexpr float kUnreachable = std::numeric_limits<float>::infinity();
constexpr double kImpossible = -std::numeric_limits<double>::infinity();

enum class PerfectInterval
{
    None,
    Fifth,
    Octave
};

bool usesRules(LeadingMode mode) noexcept
{
    return mode != LeadingMode::Proximity;
}

bool isDominant(ChordQuality quality) noexcept
{
    return quality == ChordQuality::Dominant7 || quality == ChordQuality::Dominant7Flat9 ||
           quality == ChordQuality::Altered || quality == ChordQuality::Dominant7Sus4;
}

bool isTensionRole(ToneRole role) noexcept
{
    return role == ToneRole::Ninth || role == ToneRole::Eleventh || role == ToneRole::Thirteenth;
}

bool isAlteredTension(const Chord& chord, int note) noexcept
{
    const int interval = pitchClassOf(note - chord.root);
    const bool altered = std::find(kAlteredIntervals.begin(), kAlteredIntervals.end(), interval) !=
                         kAlteredIntervals.end();
    return altered && isTensionRole(roleOf(chord, note));
}

PerfectInterval perfectIntervalOf(int semitones) noexcept
{
    if (semitones <= 0)
        return PerfectInterval::None;

    const int intervalClass = semitones % kPitchClasses;
    if (intervalClass == kPerfectFifthClass)
        return PerfectInterval::Fifth;
    if (intervalClass == kOctaveClass)
        return PerfectInterval::Octave;
    return PerfectInterval::None;
}

bool movesTogether(int lowerMotion, int upperMotion) noexcept
{
    return (lowerMotion > 0 && upperMotion > 0) || (lowerMotion < 0 && upperMotion < 0);
}

float unaryCost(const VoiceLeadingRequest& request, int source, int target) noexcept
{
    const int motion = target - source;
    const int distance = std::abs(motion);
    float cost = static_cast<float>(distance) + kLeapPenaltyFactor * static_cast<float>(std::max(0, distance - kLeapThreshold));
    if (request.registerPull > 0.0f)
        cost += request.registerPull * kHalf * static_cast<float>(std::abs(2 * target - (request.low + request.high)));

    if (!usesRules(request.mode))
        return cost;

    const ToneRole sourceRole = roleOf(request.from, source);

    if (motion == 0)
        cost += kCommonToneReward;
    if (sourceRole == ToneRole::Seventh && (motion == kHalfStepDown || motion == kWholeStepDown))
        cost += kSeventhResolutionReward;
    if (isDominant(request.from.quality) && sourceRole == ToneRole::Third && motion == kHalfStepUp)
        cost += kLeadingToneReward;
    if (isAlteredTension(request.from, source) && motion == kHalfStepDown)
        cost += kAlteredTensionReward;

    return cost;
}

float adjacentCost(const VoiceLeadingRequest& request, int lowerSource, int lowerTarget, int upperSource,
                   int upperTarget) noexcept
{
    if (!usesRules(request.mode))
        return 0.0f;

    float cost = 0.0f;
    const PerfectInterval before = perfectIntervalOf(upperSource - lowerSource);
    const PerfectInterval after = perfectIntervalOf(upperTarget - lowerTarget);

    if (before != PerfectInterval::None && before == after &&
        movesTogether(lowerTarget - lowerSource, upperTarget - upperSource))
        cost += kParallelPerfectPenalty;

    if (upperTarget - lowerTarget > kWideGapLimit)
        cost += kWideGapPenalty;

    return cost;
}

int nextNoteAbove(int note, int pitchClass) noexcept
{
    return note + 1 + pitchClassOf(pitchClass - note - 1);
}

int fifthOf(const Chord& chord) noexcept
{
    const auto& definition = definitionOf(chord.quality);
    for (std::size_t index = 0; index < definition.toneCount; ++index)
    {
        const int pitchClass = pitchClassOf(chord.root + definition.tones[index]);
        if (roleOf(chord, pitchClass) == ToneRole::Fifth)
            return pitchClass;
    }
    return chord.root;
}

enum class RepeatPolicy
{
    RootThenFifth,
    AllRequiredTones
};

using PitchClassSlots = std::array<int, kMaxVoices>;

PitchClassSlots pitchClassesFor(const Chord& chord, int voices, RepeatPolicy policy) noexcept
{
    PitchClassSlots pitchClasses{};
    const ChordTones required = requiredTones(chord);
    const int fifth = fifthOf(chord);
    int filled = 0;

    for (const auto pitchClass : required)
    {
        if (filled == voices)
            break;
        pitchClasses[static_cast<std::size_t>(filled++)] = pitchClass;
    }

    for (int repeat = 0; filled < voices; ++repeat)
    {
        const bool addRoot = repeat % 2 == 0;
        const int rootOrFifth = addRoot ? chord.root : fifth;
        const int cycled = required[static_cast<std::size_t>(repeat) % required.size()];
        pitchClasses[static_cast<std::size_t>(filled++)] = policy == RepeatPolicy::RootThenFifth ? rootOrFifth : cycled;
    }

    return pitchClasses;
}

bool searchVoicing(PitchClassSlots pitchClasses, int voices, int low, int high, int doubledCentre,
                   PitchClassSlots& best) noexcept
{
    const auto voiceSlots = static_cast<std::ptrdiff_t>(voices);
    std::sort(pitchClasses.begin(), pitchClasses.begin() + voiceSlots);

    PitchClassSlots notes{};
    int bestDistance = std::numeric_limits<int>::max();
    bool found = false;

    do
    {
        for (int bottom = low; bottom <= high; ++bottom)
        {
            if (pitchClassOf(bottom) != pitchClasses[0])
                continue;

            notes[0] = bottom;
            int distance = std::abs(2 * bottom - doubledCentre);
            bool fits = true;

            for (std::size_t voice = 1; voice < static_cast<std::size_t>(voices); ++voice)
            {
                notes[voice] = nextNoteAbove(notes[voice - 1], pitchClasses[voice]);
                fits = notes[voice] <= high;
                if (!fits)
                    break;
                distance += std::abs(2 * notes[voice] - doubledCentre);
            }

            if (!fits)
                break;

            const bool closer = distance < bestDistance;
            const bool lowerTie = distance == bestDistance &&
                                  std::lexicographical_compare(notes.begin(), notes.begin() + voiceSlots,
                                                               best.begin(), best.begin() + voiceSlots);
            if (closer || lowerTie)
            {
                best = notes;
                bestDistance = distance;
                found = true;
            }
        }
    } while (std::next_permutation(pitchClasses.begin(), pitchClasses.begin() + voiceSlots));

    return found;
}

class LogSum
{
public:
    void add(double logValue) noexcept
    {
        if (logValue == kImpossible)
            return;

        if (logValue > maximum)
        {
            scaled = scaled * std::exp(maximum - logValue) + 1.0;
            maximum = logValue;
        }
        else
        {
            scaled += std::exp(logValue - maximum);
        }
    }

    double value() const noexcept { return maximum == kImpossible ? kImpossible : maximum + std::log(scaled); }

private:
    double maximum = kImpossible;
    double scaled = 0.0;
};
}

VoiceLeadingResult VoiceLeader::solve(const VoiceLeadingRequest& request) noexcept
{
    VoiceLeadingResult result{};
    activeRequest = &request;
    voiceCount = static_cast<int>(request.source.size());

    if (voiceCount == 0)
        return result;

    inverseTemperature = 1.0 / static_cast<double>(std::max(request.temperature, kMinimumTemperature));
    buildCandidates();

    const ChordTones required = requiredTones(request.to);
    const int coverable = std::min({voiceCount, static_cast<int>(required.size()), kMaxCoveredTones});

    for (int coveredTones = coverable; coveredTones >= 0; --coveredTones)
    {
        assignCoverage(required, coveredTones);
        random = Random{request.seed};

        const bool solved =
            request.mode == LeadingMode::Probabilistic ? sampleProbabilistic(result) : solveOptimal(result);

        if (solved)
        {
            result.cost = transitionCost(request, result.target);
            return result;
        }
    }

    result.target = initialVoicing(request.to, voiceCount, request.low, request.high);
    result.cost = result.target.size() == request.source.size() ? transitionCost(request, result.target) : 0.0f;
    return result;
}

Voicing VoiceLeader::initialVoicing(const Chord& chord, int voiceCount, int low, int high) noexcept
{
    const int voices = std::clamp(voiceCount, 1, kMaxVoices);
    const int doubledCentre = low + high;
    std::array<int, kMaxVoices> best{};
    bool found = false;

    for (const auto policy : {RepeatPolicy::RootThenFifth, RepeatPolicy::AllRequiredTones})
    {
        found = searchVoicing(pitchClassesFor(chord, voices, policy), voices, low, high, doubledCentre, best);
        if (found)
            break;
    }

    for (int widening = kPitchClasses; !found; widening += kPitchClasses)
    {
        const int widerLow = std::max(kLowestMidiNote, low - widening);
        const int widerHigh = std::min(kHighestMidiNote, high + widening);
        found = searchVoicing(pitchClassesFor(chord, voices, RepeatPolicy::AllRequiredTones), voices, widerLow,
                              widerHigh, doubledCentre, best);
        if (widerLow == kLowestMidiNote && widerHigh == kHighestMidiNote)
            break;
    }

    Voicing voicing;
    if (found)
        for (std::size_t voice = 0; voice < static_cast<std::size_t>(voices); ++voice)
            voicing.push_back(best[voice]);
    return voicing;
}

float VoiceLeader::transitionCost(const VoiceLeadingRequest& request, const Voicing& target) noexcept
{
    if (target.size() != request.source.size())
        return kUnreachable;

    float cost = 0.0f;
    for (std::size_t voice = 0; voice < target.size(); ++voice)
    {
        cost += unaryCost(request, request.source[voice], target[voice]);
        if (voice > 0)
            cost += adjacentCost(request, request.source[voice - 1], target[voice - 1], request.source[voice],
                                 target[voice]);
    }
    return cost;
}

void VoiceLeader::buildCandidates() noexcept
{
    const VoiceLeadingRequest& request = *activeRequest;
    const unsigned chordMask = pitchClassMask(request.to);

    auto isChordNote = [chordMask](int note) { return (chordMask >> pitchClassOf(note) & 1u) != 0; };

    for (std::size_t voice = 0; voice < static_cast<std::size_t>(voiceCount); ++voice)
    {
        const int source = request.source[voice];
        auto& notes = candidateNotes[voice];
        int& count = candidateCounts[voice];
        count = 0;

        const int lowest = std::max(request.low, source - kCandidateReach);
        const int highest = std::min(request.high, source + kCandidateReach);
        for (int note = lowest; note <= highest; ++note)
            if (isChordNote(note))
                notes[static_cast<std::size_t>(count++)] = note;

        if (count == 0)
        {
            int nearest = std::numeric_limits<int>::max();
            for (int note = request.low; note <= request.high; ++note)
                if (isChordNote(note))
                    nearest = std::min(nearest, std::abs(note - source));

            for (int note = request.low; note <= request.high; ++note)
                if (isChordNote(note) && std::abs(note - source) == nearest)
                    notes[static_cast<std::size_t>(count++)] = note;
        }

        for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(count); ++candidate)
            candidateCosts[voice][candidate] = unaryCost(request, source, notes[candidate]);
    }
}

void VoiceLeader::assignCoverage(const ChordTones& required, int coveredTones) noexcept
{
    fullMask = (1u << coveredTones) - 1u;
    maskLimit = 1u << coveredTones;

    for (std::size_t voice = 0; voice < static_cast<std::size_t>(voiceCount); ++voice)
    {
        for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(candidateCounts[voice]); ++candidate)
        {
            const int pitchClass = pitchClassOf(candidateNotes[voice][candidate]);
            unsigned bit = 0;
            for (std::size_t tone = 0; tone < static_cast<std::size_t>(coveredTones); ++tone)
                if (required[tone] == pitchClass)
                    bit = 1u << tone;
            candidateBits[voice][candidate] = bit;
        }
    }
}

float VoiceLeader::stepCost(int upperVoice, int lowerCandidate, int upperCandidate) const noexcept
{
    const VoiceLeadingRequest& request = *activeRequest;
    const auto upper = static_cast<std::size_t>(upperVoice);
    const auto lower = upper - 1;
    const auto lowerIndex = static_cast<std::size_t>(lowerCandidate);
    const auto upperIndex = static_cast<std::size_t>(upperCandidate);

    return candidateCosts[upper][upperIndex] + adjacentCost(request, request.source[lower],
                                                            candidateNotes[lower][lowerIndex],
                                                            request.source[upper], candidateNotes[upper][upperIndex]);
}

bool VoiceLeader::solveOptimal(VoiceLeadingResult& result) noexcept
{
    const int last = voiceCount - 1;
    const auto lastIndex = static_cast<std::size_t>(last);

    for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(candidateCounts[lastIndex]); ++candidate)
        for (unsigned mask = 0; mask < maskLimit; ++mask)
            costToGo[lastIndex][candidate][mask] = mask == fullMask ? 0.0f : kUnreachable;

    for (int voice = last - 1; voice >= 0; --voice)
    {
        const auto lower = static_cast<std::size_t>(voice);
        const auto upper = lower + 1;

        for (int candidate = 0; candidate < candidateCounts[lower]; ++candidate)
        {
            const int lowerNote = candidateNotes[lower][static_cast<std::size_t>(candidate)];

            for (unsigned mask = 0; mask < maskLimit; ++mask)
            {
                float best = kUnreachable;

                for (int next = 0; next < candidateCounts[upper]; ++next)
                {
                    const auto nextIndex = static_cast<std::size_t>(next);
                    if (candidateNotes[upper][nextIndex] <= lowerNote)
                        continue;

                    const float remaining = costToGo[upper][nextIndex][mask | candidateBits[upper][nextIndex]];
                    if (remaining == kUnreachable)
                        continue;

                    best = std::min(best, stepCost(voice + 1, candidate, next) + remaining);
                }

                costToGo[lower][static_cast<std::size_t>(candidate)][mask] = best;
            }
        }
    }

    int chosen = -1;
    float bestTotal = kUnreachable;

    for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(candidateCounts[0]); ++candidate)
    {
        const float remaining = costToGo[0][candidate][candidateBits[0][candidate]];
        if (remaining == kUnreachable)
            continue;

        const float total = candidateCosts[0][candidate] + remaining;
        if (chosen < 0 || total < bestTotal - kCostTolerance)
        {
            chosen = static_cast<int>(candidate);
            bestTotal = total;
        }
    }

    if (chosen < 0)
        return false;

    result.target.clear();
    unsigned mask = candidateBits[0][static_cast<std::size_t>(chosen)];
    result.target.push_back(candidateNotes[0][static_cast<std::size_t>(chosen)]);

    for (int voice = 1; voice < voiceCount; ++voice)
    {
        const auto lower = static_cast<std::size_t>(voice - 1);
        const auto upper = static_cast<std::size_t>(voice);
        const float expected = costToGo[lower][static_cast<std::size_t>(chosen)][mask];
        const int lowerNote = candidateNotes[lower][static_cast<std::size_t>(chosen)];

        for (int next = 0; next < candidateCounts[upper]; ++next)
        {
            const auto nextIndex = static_cast<std::size_t>(next);
            if (candidateNotes[upper][nextIndex] <= lowerNote)
                continue;

            const unsigned nextMask = mask | candidateBits[upper][nextIndex];
            const float remaining = costToGo[upper][nextIndex][nextMask];
            if (remaining == kUnreachable)
                continue;

            if (std::abs(stepCost(voice, chosen, next) + remaining - expected) <= kCostTolerance)
            {
                chosen = next;
                mask = nextMask;
                break;
            }
        }

        result.target.push_back(candidateNotes[upper][static_cast<std::size_t>(chosen)]);
    }

    return true;
}

void VoiceLeader::normaliseLayer(int voice) noexcept
{
    const auto layer = static_cast<std::size_t>(voice);
    LogSum total;

    for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(candidateCounts[layer]); ++candidate)
        for (unsigned mask = 0; mask < maskLimit; ++mask)
            total.add(logWeights[layer][candidate][mask]);

    const double logTotal = total.value();
    if (logTotal == kImpossible)
        return;

    for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(candidateCounts[layer]); ++candidate)
        for (unsigned mask = 0; mask < maskLimit; ++mask)
            if (logWeights[layer][candidate][mask] != kImpossible)
                logWeights[layer][candidate][mask] -= logTotal;
}

void VoiceLeader::forwardFilter() noexcept
{
    for (std::size_t candidate = 0; candidate < static_cast<std::size_t>(candidateCounts[0]); ++candidate)
        for (unsigned mask = 0; mask < maskLimit; ++mask)
            logWeights[0][candidate][mask] = mask == candidateBits[0][candidate]
                                                 ? -static_cast<double>(candidateCosts[0][candidate]) *
                                                       inverseTemperature
                                                 : kImpossible;
    normaliseLayer(0);

    for (int voice = 1; voice < voiceCount; ++voice)
    {
        const auto upper = static_cast<std::size_t>(voice);
        const auto lower = upper - 1;

        for (int candidate = 0; candidate < candidateCounts[upper]; ++candidate)
        {
            const auto candidateIndex = static_cast<std::size_t>(candidate);
            const unsigned bit = candidateBits[upper][candidateIndex];
            const int note = candidateNotes[upper][candidateIndex];

            for (unsigned mask = 0; mask < maskLimit; ++mask)
            {
                double& weight = logWeights[upper][candidateIndex][mask];

                if (bit != 0 && (mask & bit) == 0)
                {
                    weight = kImpossible;
                    continue;
                }

                LogSum sum;
                for (int previous = 0; previous < candidateCounts[lower]; ++previous)
                {
                    const auto previousIndex = static_cast<std::size_t>(previous);
                    if (candidateNotes[lower][previousIndex] >= note)
                        continue;

                    const double step = static_cast<double>(stepCost(voice, previous, candidate)) * inverseTemperature;
                    sum.add(logWeights[lower][previousIndex][mask] - step);
                    if (bit != 0)
                        sum.add(logWeights[lower][previousIndex][mask & ~bit] - step);
                }
                weight = sum.value();
            }
        }

        normaliseLayer(voice);
    }
}

bool VoiceLeader::sampleChoice(std::size_t optionCount, std::size_t& chosen) noexcept
{
    double maximum = kImpossible;
    for (std::size_t option = 0; option < optionCount; ++option)
        maximum = std::max(maximum, optionLogWeights[option]);

    if (maximum == kImpossible)
        return false;

    double total = 0.0;
    for (std::size_t option = 0; option < optionCount; ++option)
        total += std::exp(optionLogWeights[option] - maximum);

    const double threshold = static_cast<double>(random.nextFloat()) * total;
    double accumulated = 0.0;

    for (std::size_t option = 0; option < optionCount; ++option)
    {
        const double weight = std::exp(optionLogWeights[option] - maximum);
        if (weight <= 0.0)
            continue;

        chosen = option;
        accumulated += weight;
        if (threshold < accumulated)
            return true;
    }

    return true;
}

bool VoiceLeader::sampleProbabilistic(VoiceLeadingResult& result) noexcept
{
    forwardFilter();

    const int last = voiceCount - 1;
    const auto lastIndex = static_cast<std::size_t>(last);
    std::size_t optionCount = 0;

    for (int candidate = 0; candidate < candidateCounts[lastIndex]; ++candidate)
    {
        options[optionCount] = {candidate, fullMask};
        optionLogWeights[optionCount++] = logWeights[lastIndex][static_cast<std::size_t>(candidate)][fullMask];
    }

    std::size_t chosen = 0;
    if (!sampleChoice(optionCount, chosen))
        return false;

    std::array<int, kMaxVoices> chosenCandidates{};
    chosenCandidates[lastIndex] = options[chosen].candidate;
    unsigned mask = options[chosen].mask;

    for (int voice = last - 1; voice >= 0; --voice)
    {
        const auto lower = static_cast<std::size_t>(voice);
        const auto upper = lower + 1;
        const int upperCandidate = chosenCandidates[upper];
        const auto upperIndex = static_cast<std::size_t>(upperCandidate);
        const unsigned bit = candidateBits[upper][upperIndex];
        optionCount = 0;

        for (int candidate = 0; candidate < candidateCounts[lower]; ++candidate)
        {
            const auto candidateIndex = static_cast<std::size_t>(candidate);
            if (candidateNotes[lower][candidateIndex] >= candidateNotes[upper][upperIndex])
                continue;

            const double step = static_cast<double>(stepCost(voice + 1, candidate, upperCandidate)) * inverseTemperature;
            options[optionCount] = {candidate, mask};
            optionLogWeights[optionCount++] = logWeights[lower][candidateIndex][mask] - step;

            if (bit != 0 && (mask & bit) != 0)
            {
                options[optionCount] = {candidate, mask & ~bit};
                optionLogWeights[optionCount++] = logWeights[lower][candidateIndex][mask & ~bit] - step;
            }
        }

        if (!sampleChoice(optionCount, chosen))
            return false;

        chosenCandidates[lower] = options[chosen].candidate;
        mask = options[chosen].mask;
    }

    result.target.clear();
    for (std::size_t voice = 0; voice < static_cast<std::size_t>(voiceCount); ++voice)
        result.target.push_back(candidateNotes[voice][static_cast<std::size_t>(chosenCandidates[voice])]);

    return true;
}
}
