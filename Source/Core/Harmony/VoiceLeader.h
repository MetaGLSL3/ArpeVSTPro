#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Random.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordQuality.h"

namespace arpe
{
enum class LeadingMode : std::uint8_t
{
    Proximity,
    ResolutionRules,
    Probabilistic
};

using Voicing = FixedVector<int, kMaxVoices>;

struct VoiceLeadingRequest
{
    Voicing source;
    Chord from;
    Chord to;
    int low;
    int high;
    LeadingMode mode;
    float temperature;
    std::uint64_t seed;
    float registerPull = 0.0f;
};

struct VoiceLeadingResult
{
    Voicing target;
    float cost;
};

constexpr int largestChordToneCount() noexcept
{
    int largest = 0;
    for (const auto& definition : kChordQualities)
        largest = definition.toneCount > largest ? definition.toneCount : largest;
    return largest;
}

class VoiceLeader
{
public:
    VoiceLeadingResult solve(const VoiceLeadingRequest& request) noexcept;

    static Voicing initialVoicing(const Chord& chord, int voiceCount, int low, int high) noexcept;
    static float transitionCost(const VoiceLeadingRequest& request, const Voicing& target) noexcept;

    static constexpr int kCandidateReach = 12;
    static constexpr int kMaxCandidates = 2 * kCandidateReach + 1;

private:
    static constexpr int kMaxCoveredTones = largestChordToneCount();
    static constexpr int kMaskCount = 1 << kMaxCoveredTones;

    template <typename Value>
    using Layered = std::array<std::array<std::array<Value, kMaskCount>, kMaxCandidates>, kMaxVoices>;

    struct Choice
    {
        int candidate;
        unsigned mask;
    };

    void buildCandidates() noexcept;
    void assignCoverage(const ChordTones& required, int coveredTones) noexcept;
    float stepCost(int upperVoice, int lowerCandidate, int upperCandidate) const noexcept;
    bool solveOptimal(VoiceLeadingResult& result) noexcept;
    bool sampleProbabilistic(VoiceLeadingResult& result) noexcept;
    void forwardFilter() noexcept;
    void normaliseLayer(int voice) noexcept;
    bool sampleChoice(std::size_t optionCount, std::size_t& chosen) noexcept;

    const VoiceLeadingRequest* activeRequest = nullptr;
    int voiceCount = 0;
    unsigned fullMask = 0;
    unsigned maskLimit = 1;
    double inverseTemperature = 1.0;
    Random random{0};

    std::array<int, kMaxVoices> candidateCounts{};
    std::array<std::array<int, kMaxCandidates>, kMaxVoices> candidateNotes{};
    std::array<std::array<unsigned, kMaxCandidates>, kMaxVoices> candidateBits{};
    std::array<std::array<float, kMaxCandidates>, kMaxVoices> candidateCosts{};
    Layered<float> costToGo{};
    Layered<double> logWeights{};
    std::array<Choice, 2 * kMaxCandidates> options{};
    std::array<double, 2 * kMaxCandidates> optionLogWeights{};
};
}
