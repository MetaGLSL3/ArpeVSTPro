#include "Plugin/Sound/AdditiveVoice.h"

namespace arpe
{
namespace
{
struct AdditivePatch
{
    std::array<double, AdditiveVoice::kMaxPartials> ratios;
    std::array<float, AdditiveVoice::kMaxPartials> levels;
    int partials;
    double partialSeconds;
    double noiseSeconds;
    float noiseLevel;
    double noiseCutoff;
    double attack;
    double decay;
    float sustain;
    double release;
    float gain;
};

constexpr AdditivePatch kFeltKeys{{1.0, 2.0, 3.0, 4.0, 5.0, 6.02, 0.0, 0.0, 0.0},
                                  {1.0f, 0.45f, 0.25f, 0.12f, 0.07f, 0.04f, 0.0f, 0.0f, 0.0f},
                                  6,
                                  3.0,
                                  0.015,
                                  0.25f,
                                  2000.0,
                                  0.003,
                                  4.0,
                                  0.0f,
                                  0.35,
                                  0.45f};
constexpr AdditivePatch kDrawbarOrgan{{0.5, 1.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0},
                                      {0.8f, 0.6f, 0.8f, 0.5f, 0.3f, 0.25f, 0.15f, 0.1f, 0.1f},
                                      9,
                                      0.0,
                                      0.004,
                                      0.3f,
                                      6000.0,
                                      0.004,
                                      0.1,
                                      1.0f,
                                      0.05,
                                      0.16f};
constexpr int kMiddleNote = 60;
constexpr double kDampingOctaves = 24.0;
constexpr float kBrightnessFloor = 0.5f;
}

void AdditiveVoice::start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
                          std::uint32_t seed) noexcept
{
    const AdditivePatch& patch = instrument == InstrumentId::DrawbarOrgan ? kDrawbarOrgan : kFeltKeys;
    const double frequency = dsp::frequencyOf(note);
    const double damping = std::pow(0.5, (note - kMiddleNote) / kDampingOctaves);
    partialCount = 0;
    for (int partial = 0; partial < patch.partials; ++partial)
    {
        const auto index = static_cast<std::size_t>(partial);
        const double increment = frequency * patch.ratios[index] / sampleRate;
        if (increment >= dsp::kHighestRatio)
            continue;
        const auto slot = static_cast<std::size_t>(partialCount++);
        phases[slot] = 0.0;
        increments[slot] = increment;
        amplitudes[slot] = patch.levels[index];
        decays[slot] = patch.partialSeconds > 0.0
                           ? dsp::decayCoefficient(patch.partialSeconds * damping / (partial + 1), sampleRate)
                           : 1.0f;
    }
    noise.seed(seed);
    noiseFilter.reset();
    noiseFilter.setCoefficient(dsp::onePoleCoefficient(patch.noiseCutoff * (kBrightnessFloor + brightness), sampleRate));
    noiseLevel = patch.noiseLevel * velocity;
    noiseDecay = dsp::decayCoefficient(patch.noiseSeconds, sampleRate);
    gain = patch.gain * velocity;
    envelope.configure(sampleRate, patch.attack, patch.decay * damping, patch.sustain, patch.release);
    envelope.start();
}

float AdditiveVoice::next() noexcept
{
    double sum = 0.0;
    for (std::size_t partial = 0; partial < static_cast<std::size_t>(partialCount); ++partial)
    {
        sum += amplitudes[partial] * dsp::sine(phases[partial]);
        phases[partial] = dsp::advance(phases[partial], increments[partial]);
        amplitudes[partial] *= decays[partial];
    }
    const float click = noiseFilter.lowPass(noise.next()) * noiseLevel;
    noiseLevel *= noiseDecay;
    return (static_cast<float>(sum) + click) * envelope.next() * gain;
}
}
