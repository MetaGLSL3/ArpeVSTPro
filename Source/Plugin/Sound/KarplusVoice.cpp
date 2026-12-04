#include "Plugin/Sound/KarplusVoice.h"

namespace arpe
{
namespace
{
struct KarplusPatch
{
    float damping;
    double excitationCutoff;
    double bodyCutoff;
    float thump;
    double thumpSeconds;
    double decay;
    double release;
    float gain;
};

constexpr KarplusPatch kNylonPluck{0.996f, 4000.0, 3500.0, 0.0f, 0.01, 3.0, 0.2, 0.6f};
constexpr KarplusPatch kUprightBass{0.993f, 900.0, 700.0, 0.6f, 0.05, 2.0, 0.12, 0.8f};
constexpr double kAttackSeconds = 0.001;
constexpr double kOctave = 2.0;
constexpr float kBrightnessFloor = 0.5f;
constexpr float kAveraging = 0.5f;
}

void KarplusVoice::start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
                         std::uint32_t seed) noexcept
{
    const KarplusPatch& patch = instrument == InstrumentId::UprightBass ? kUprightBass : kNylonPluck;
    double frequency = dsp::frequencyOf(note);
    while (sampleRate / frequency >= kDelayCapacity - 1)
        frequency *= kOctave;
    length = std::clamp(static_cast<int>(sampleRate / frequency + 0.5), 2, kDelayCapacity - 1);
    position = 0;
    previous = 0.0f;
    damping = patch.damping;

    dsp::Noise noise;
    noise.seed(seed);
    dsp::OnePole excitation;
    excitation.setCoefficient(
        dsp::onePoleCoefficient(patch.excitationCutoff * (kBrightnessFloor + brightness) * velocity, sampleRate));
    for (int index = 0; index < length; ++index)
        line[static_cast<std::size_t>(index)] = excitation.lowPass(noise.next());

    body.reset();
    body.setCoefficient(dsp::onePoleCoefficient(patch.bodyCutoff * (kBrightnessFloor + brightness), sampleRate));
    thumpLevel = patch.thump * velocity;
    thumpDecay = dsp::decayCoefficient(patch.thumpSeconds, sampleRate);
    thumpPhase = 0.0;
    thumpIncrement = frequency / sampleRate;
    gain = patch.gain * velocity;
    envelope.configure(sampleRate, kAttackSeconds, patch.decay, 0.0f, patch.release);
    envelope.start();
}

float KarplusVoice::next() noexcept
{
    const auto index = static_cast<std::size_t>(position);
    const float current = line[index];
    const float averaged = damping * kAveraging * (current + previous);
    previous = current;
    line[index] = averaged;
    position = position + 1 >= length ? 0 : position + 1;

    const float thump = thumpLevel * static_cast<float>(dsp::sine(thumpPhase));
    thumpLevel *= thumpDecay;
    thumpPhase = dsp::advance(thumpPhase, thumpIncrement);
    return (body.lowPass(current) + thump) * envelope.next() * gain;
}
}
