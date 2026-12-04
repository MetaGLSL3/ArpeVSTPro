#pragma once

#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Plugin/Sound/SoundSettings.h"

namespace arpe
{
class EffectsBus
{
public:
    static constexpr double kLongestDelaySeconds = 2.0;

    void prepare(double sampleRate);
    void configure(const SoundSettings& settings, double samplesPerQuarter) noexcept;
    void reset() noexcept;
    void process(float* reverbInput, const float* delayInput, float* left, float* right, int numSamples) noexcept;

    static double beatsOf(DelayTime time) noexcept;

private:
    juce::Reverb reverb;
    std::vector<float> leftLine;
    std::vector<float> rightLine;
    std::vector<float> reverbRight;
    int writeIndex = 0;
    int delaySamples = 1;
    float feedback = 0.0f;
    bool silent = true;
};
}
