#pragma once

#include "Plugin/Sound/DspBasics.h"
#include "Plugin/Sound/InstrumentId.h"

namespace arpe
{
class FmVoice
{
public:
    void start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness) noexcept;
    void release() noexcept { envelope.release(); }
    bool active() const noexcept { return envelope.active(); }
    bool releasing() const noexcept { return envelope.releasing(); }
    float next() noexcept;

private:
    double carrierPhase = 0.0;
    double modulatorPhase = 0.0;
    double transientPhase = 0.0;
    double carrierIncrement = 0.0;
    double modulatorIncrement = 0.0;
    double transientIncrement = 0.0;
    float index = 0.0f;
    float indexDecay = 0.0f;
    float transientIndex = 0.0f;
    float transientDecay = 0.0f;
    float gain = 0.0f;
    dsp::Envelope envelope;
};
}
