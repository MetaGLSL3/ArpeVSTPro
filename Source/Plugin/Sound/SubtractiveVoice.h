#pragma once

#include <array>

#include "Plugin/Sound/DspBasics.h"
#include "Plugin/Sound/InstrumentId.h"

namespace arpe
{
enum class Wave : std::uint8_t
{
    Saw,
    Square,
    Triangle,
    Sine
};

class SubtractiveVoice
{
public:
    static constexpr int kMaxOscillators = 7;

    void start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
               std::uint32_t seed) noexcept;
    void release() noexcept
    {
        envelope.release();
        filterEnvelope.release();
    }
    bool active() const noexcept { return envelope.active(); }
    bool releasing() const noexcept { return envelope.releasing(); }
    float next() noexcept;

private:
    void updateFilter() noexcept;

    std::array<double, kMaxOscillators> phases{};
    std::array<double, kMaxOscillators> increments{};
    std::array<Wave, kMaxOscillators> waves{};
    int oscillatorCount = 0;
    double subPhase = 0.0;
    double lfoPhase = 0.0;
    double lfoIncrement = 0.0;
    double vibratoPhase = 0.0;
    double vibratoIncrement = 0.0;
    float chorusDepth = 0.0f;
    float vibratoDepth = 0.0f;
    std::uint32_t vibratoDelaySamples = 0;
    std::uint32_t age = 0;
    float subLevel = 0.0f;
    float noiseLevel = 0.0f;
    float oscillatorGain = 0.0f;
    double cutoff = 0.0;
    double filterAmount = 0.0;
    double sampleRate = 44100.0;
    float gain = 0.0f;
    dsp::Noise noise;
    dsp::OnePole noiseFilter;
    dsp::OnePole firstPole;
    dsp::OnePole secondPole;
    dsp::Envelope envelope;
    dsp::Envelope filterEnvelope;
};
}
