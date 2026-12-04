#pragma once

#include <array>

#include "Plugin/Sound/DspBasics.h"

namespace arpe
{
enum class DrumSound : std::uint8_t
{
    Kick,
    Snare,
    Rim,
    Clap,
    ClosedHat,
    OpenHat,
    Tom,
    Crash,
    Ride,
    Shaker,
    Percussion
};

class DrumVoice
{
public:
    static constexpr int kMetalPartials = 6;

    static DrumSound soundOf(int note) noexcept;

    void start(int note, float velocity, double sampleRate, float brightness, std::uint32_t seed) noexcept;
    void release() noexcept {}
    bool active() const noexcept { return level > dsp::kSilence; }
    bool releasing() const noexcept { return false; }
    float next() noexcept;

private:
    double phase = 0.0;
    double startFrequency = 0.0;
    double endFrequency = 0.0;
    double sampleRate = 44100.0;
    float sweep = 0.0f;
    float sweepDecay = 0.0f;
    float tone = 0.0f;
    float toneDecay = 0.0f;
    float noiseLevel = 0.0f;
    float noiseDecay = 0.0f;
    float metal = 0.0f;
    int burstSamples = 0;
    int bursts = 0;
    int age = 0;
    float gain = 0.0f;
    float level = 0.0f;
    std::array<double, kMetalPartials> metalPhases{};
    std::array<double, kMetalPartials> metalIncrements{};
    dsp::Noise noise;
    dsp::OnePole highPass;
    dsp::OnePole lowPass;
};
}
