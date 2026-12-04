#pragma once

#include <array>

#include "Plugin/Sound/DspBasics.h"
#include "Plugin/Sound/InstrumentId.h"

namespace arpe
{
class ModalVoice
{
public:
    static constexpr int kModes = 3;

    void start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness) noexcept;
    void release() noexcept { envelope.release(); }
    bool active() const noexcept { return envelope.active() && amplitudes[0] > dsp::kSilence; }
    bool releasing() const noexcept { return envelope.releasing(); }
    float next() noexcept;

private:
    std::array<double, kModes> phases{};
    std::array<double, kModes> increments{};
    std::array<float, kModes> amplitudes{};
    std::array<float, kModes> decays{};
    double tremoloPhase = 0.0;
    double tremoloIncrement = 0.0;
    float tremoloDepth = 0.0f;
    float gain = 0.0f;
    dsp::Envelope envelope;
};
}
