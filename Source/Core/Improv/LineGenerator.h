#pragma once

#include <array>
#include <cstdint>

#include "Core/Random.h"
#include "Core/Theory/ChordScaleSelector.h"

namespace arpe
{
inline constexpr int kMaxLineSteps = 128;
inline constexpr int kBeamWidth = 16;
inline constexpr int kBestPaths = 4;

struct LineStep
{
    const PitchClassClasses* classes = nullptr;
    std::uint16_t preferredMask = 0;
    std::uint16_t hardMask = 0xFFF;
    std::uint16_t favouredMask = 0;
    std::uint16_t functionToneMask = 0;
    std::uint16_t chordArrivalMask = 0;
    std::uint16_t resolutionArrivalMask = 0;
    int fixedPitch = -1;
    int motifPitch = -1;
    bool strong = false;
    double desired = 60.0;
    double registerCentre = 60.0;
};

struct LineScoringWeights
{
    double harmonicFunction = 0.35;
    double chordGuideArrival = 1.5;
    double voiceLeading = 1.0;
    double resolution = 2.0;
    double metricalPlacement = 1.0;
    double contour = 1.0;
    double motifRelationship = 0.08;
    double registerPosition = 0.025;
    double tensionBudget = 1.0;
};

struct LineParameters
{
    int low = 48;
    int high = 84;
    double creativity = 0.5;
    double leaps = 0.35;
    double tension = 0.5;
    double chromatic = 0.2;
    double chromaticFactor = 1.0;
    bool repeatedNotes = false;
    double fourthReward = 0.0;
    bool octaveLeaps = false;
    double favouredReward = 0.0;
    double costScale = 1.0;
    bool strict = false;
    LineScoringWeights weights{};
};

struct LineContext
{
    int startPitch = 60;
    int startInterval = 0;
    bool startChromatic = false;
    int endPitch = -1;
};

class LineGenerator
{
public:
    static constexpr int kMaximumInterval = 9;
    static constexpr int kOctaveInterval = 12;
    static constexpr int kFourthInterval = 5;
    static constexpr int kStepLimitWithoutLeaps = 7;
    static constexpr double kRepeatCost = 0.8;
    static constexpr double kRecoveryCost = 4.0;
    static constexpr double kChainedLeapCost = 6.0;
    static constexpr double kContourCost = 0.15;
    static constexpr double kTemperatureBase = 0.2;
    static constexpr double kTemperatureRange = 1.3;
    static constexpr double kLeapReward = 0.5;
    static constexpr double kForbidden = 1.0e9;

    static double intervalCost(int distance) noexcept;
    static double categoryCost(NoteClass noteClass, bool strong) noexcept;

    bool generate(const LineParameters& parameters, const LineContext& context, const LineStep* steps, int count,
                  Random& random, int* output) noexcept;

private:
    struct Node
    {
        float cost = 0.0f;
        std::int8_t interval = 0;
        std::uint8_t pitch = 0;
        std::uint8_t parent = 0;
        float tensionUsed = 0.0f;
        bool chromatic = false;
    };

    static constexpr int kPitchSlots = 128;

    std::array<std::array<Node, kBeamWidth>, kMaxLineSteps> beam{};
    std::array<int, kMaxLineSteps> beamSize{};
};
}
