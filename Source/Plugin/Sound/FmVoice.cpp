#include "Plugin/Sound/FmVoice.h"

namespace arpe
{
namespace
{
struct FmPatch
{
    double ratio;
    float index;
    double indexSeconds;
    double transientRatio;
    float transientIndex;
    double transientSeconds;
    double attack;
    double decay;
    double release;
    float gain;
};

constexpr FmPatch kElectricPiano{1.0, 1.8f, 1.2, 14.0, 0.9f, 0.03, 0.002, 2.5, 0.25, 0.5f};
constexpr FmPatch kGlassBells{3.5, 2.5f, 2.0, 1.0, 0.0f, 0.01, 0.001, 3.5, 1.5, 0.4f};
constexpr float kBrightnessFloor = 0.5f;

const FmPatch& patchOf(InstrumentId instrument) noexcept
{
    return instrument == InstrumentId::GlassBells ? kGlassBells : kElectricPiano;
}
}

void FmVoice::start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness) noexcept
{
    const FmPatch& patch = patchOf(instrument);
    const double frequency = dsp::frequencyOf(note);
    carrierIncrement = std::min(frequency / sampleRate, dsp::kHighestRatio);
    modulatorIncrement = std::min(frequency * patch.ratio / sampleRate, dsp::kHighestRatio);
    transientIncrement = std::min(frequency * patch.transientRatio / sampleRate, dsp::kHighestRatio);
    carrierPhase = 0.0;
    modulatorPhase = 0.0;
    transientPhase = 0.0;
    const float colour = (kBrightnessFloor + brightness) * velocity;
    index = patch.index * colour;
    transientIndex = patch.transientIndex * colour;
    indexDecay = dsp::decayCoefficient(patch.indexSeconds, sampleRate);
    transientDecay = dsp::decayCoefficient(patch.transientSeconds, sampleRate);
    gain = patch.gain * velocity;
    envelope.configure(sampleRate, patch.attack, patch.decay, 0.0f, patch.release);
    envelope.start();
}

float FmVoice::next() noexcept
{
    const double modulation = index * dsp::sine(modulatorPhase) + transientIndex * dsp::sine(transientPhase);
    const auto output = static_cast<float>(dsp::sine(carrierPhase + modulation / dsp::kTwoPi));
    carrierPhase = dsp::advance(carrierPhase, carrierIncrement);
    modulatorPhase = dsp::advance(modulatorPhase, modulatorIncrement);
    transientPhase = dsp::advance(transientPhase, transientIncrement);
    index *= indexDecay;
    transientIndex *= transientDecay;
    return output * envelope.next() * gain;
}
}
