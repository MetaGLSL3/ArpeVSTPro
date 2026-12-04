#pragma once

#include <array>

#include "Plugin/Sound/DspBasics.h"
#include "Plugin/Sound/InstrumentId.h"

namespace arpe
{
class AdditiveVoice
{
public:
    static constexpr int kMaxPartials = 9;

    void start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
               std::uint32_t seed) noexcept;
    void release() noexcept { envelope.release(); }
    bool active() const noexcept { return envelope.active(); }
    bool releasing() const noexcept { return envelope.releasing(); }
    float next() noexcept;

private:
    std::array<double, kMaxPartials> phases{};
    std::array<double, kMaxPartials> increments{};
    std::array<float, kMaxPartials> amplitudes{};
    std::array<float, kMaxPartials> decays{};
    int partialCount = 0;
    float noiseLevel = 0.0f;
    float noiseDecay = 0.0f;
    float gain = 0.0f;
    dsp::Noise noise;
    dsp::OnePole noiseFilter;
    dsp::Envelope envelope;
};
}
