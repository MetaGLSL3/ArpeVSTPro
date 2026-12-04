#include "Plugin/Sound/EffectsBus.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr double kEighthBeats = 0.5;
constexpr double kDottedEighthBeats = 0.75;
constexpr double kQuarterBeats = 1.0;
constexpr float kReverbDamping = 0.45f;
constexpr float kReverbWidth = 1.0f;
constexpr float kHighestFeedback = 0.9f;
constexpr float kDelayReturn = 0.7f;
constexpr int kMaximumSliceSamples = 4096;
}

double EffectsBus::beatsOf(DelayTime time) noexcept
{
    switch (time)
    {
    case DelayTime::Eighth:
        return kEighthBeats;
    case DelayTime::DottedEighth:
        return kDottedEighthBeats;
    case DelayTime::Quarter:
        break;
    }
    return kQuarterBeats;
}

void EffectsBus::prepare(double sampleRate)
{
    reverb.setSampleRate(sampleRate);
    const auto capacity = static_cast<std::size_t>(kLongestDelaySeconds * sampleRate) + 1;
    leftLine.assign(capacity, 0.0f);
    rightLine.assign(capacity, 0.0f);
    reverbRight.assign(kMaximumSliceSamples, 0.0f);
    writeIndex = 0;
    silent = true;
}

void EffectsBus::configure(const SoundSettings& settings, double samplesPerQuarter) noexcept
{
    juce::Reverb::Parameters parameters;
    parameters.roomSize = settings.reverbSize;
    parameters.damping = kReverbDamping;
    parameters.wetLevel = settings.reverbLevel;
    parameters.dryLevel = 0.0f;
    parameters.width = kReverbWidth;
    reverb.setParameters(parameters);

    const int capacity = static_cast<int>(leftLine.size());
    const auto wanted = static_cast<int>(samplesPerQuarter * beatsOf(settings.delayTime));
    delaySamples = std::clamp(wanted, 1, std::max(1, capacity - 1));
    feedback = std::clamp(settings.delayFeedback, 0.0f, kHighestFeedback);
}

void EffectsBus::reset() noexcept
{
    if (silent)
        return;
    reverb.reset();
    std::fill(leftLine.begin(), leftLine.end(), 0.0f);
    std::fill(rightLine.begin(), rightLine.end(), 0.0f);
    writeIndex = 0;
    silent = true;
}

void EffectsBus::process(float* reverbInput, const float* delayInput, float* left, float* right,
                         int numSamples) noexcept
{
    const int capacity = static_cast<int>(leftLine.size());
    if (capacity < 2 || numSamples > static_cast<int>(reverbRight.size()))
        return;
    silent = false;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        int readIndex = writeIndex - delaySamples;
        if (readIndex < 0)
            readIndex += capacity;
        const auto read = static_cast<std::size_t>(readIndex);
        const auto write = static_cast<std::size_t>(writeIndex);
        const float echoLeft = leftLine[read];
        const float echoRight = rightLine[read];
        leftLine[write] = delayInput[sample] + feedback * echoRight;
        rightLine[write] = feedback * echoLeft;
        writeIndex = writeIndex + 1 >= capacity ? 0 : writeIndex + 1;
        left[sample] += echoLeft * kDelayReturn;
        right[sample] += echoRight * kDelayReturn;
    }

    std::copy(reverbInput, reverbInput + numSamples, reverbRight.begin());
    reverb.processStereo(reverbInput, reverbRight.data(), numSamples);
    for (int sample = 0; sample < numSamples; ++sample)
    {
        left[sample] += reverbInput[sample];
        right[sample] += reverbRight[static_cast<std::size_t>(sample)];
    }
}
}
