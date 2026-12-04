#pragma once

#include <array>

#include "Plugin/Sound/DspBasics.h"
#include "Plugin/Sound/InstrumentId.h"

namespace arpe
{
class KarplusVoice
{
public:
    static constexpr int kDelayCapacity = 4096;

    void start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
               std::uint32_t seed) noexcept;
    void release() noexcept { envelope.release(); }
    bool active() const noexcept { return envelope.active(); }
    bool releasing() const noexcept { return envelope.releasing(); }
    float next() noexcept;

private:
    std::array<float, kDelayCapacity> line{};
    int length = 1;
    int position = 0;
    float previous = 0.0f;
    float damping = 0.0f;
    float thumpLevel = 0.0f;
    float thumpDecay = 0.0f;
    double thumpPhase = 0.0;
    double thumpIncrement = 0.0;
    float gain = 0.0f;
    dsp::OnePole body;
    dsp::Envelope envelope;
};
}
