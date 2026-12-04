#include "Plugin/Sound/ModalVoice.h"

namespace arpe
{
namespace
{
struct ModalPatch
{
    std::array<double, ModalVoice::kModes> ratios;
    std::array<float, ModalVoice::kModes> levels;
    std::array<double, ModalVoice::kModes> seconds;
    double tremoloRate;
    float tremoloDepth;
    double release;
    float gain;
};

constexpr ModalPatch kMarimba{{1.0, 3.99, 10.65}, {1.0f, 0.35f, 0.12f}, {0.6, 0.15, 0.05}, 0.0, 0.0f, 0.15, 0.5f};
constexpr ModalPatch kVibraphone{{1.0, 3.98, 9.0}, {1.0f, 0.25f, 0.08f}, {2.5, 0.8, 0.3}, 5.0, 0.35f, 0.25, 0.45f};
constexpr int kMiddleNote = 60;
constexpr double kDecayOctaves = 24.0;
constexpr double kAttackSeconds = 0.001;
constexpr double kHoldSeconds = 0.1;
constexpr float kBrightnessFloor = 0.5f;
}

void ModalVoice::start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness) noexcept
{
    const ModalPatch& patch = instrument == InstrumentId::Vibraphone ? kVibraphone : kMarimba;
    const double frequency = dsp::frequencyOf(note);
    const double shortening = std::pow(0.5, (note - kMiddleNote) / kDecayOctaves);
    for (std::size_t mode = 0; mode < static_cast<std::size_t>(kModes); ++mode)
    {
        const double increment = frequency * patch.ratios[mode] / sampleRate;
        const bool audible = increment < dsp::kHighestRatio;
        phases[mode] = 0.0;
        increments[mode] = audible ? increment : 0.0;
        const float colour = mode == 0 ? 1.0f : kBrightnessFloor + brightness;
        amplitudes[mode] = audible ? patch.levels[mode] * colour : 0.0f;
        decays[mode] = dsp::decayCoefficient(patch.seconds[mode] * shortening, sampleRate);
    }
    tremoloPhase = 0.0;
    tremoloIncrement = patch.tremoloRate / sampleRate;
    tremoloDepth = patch.tremoloDepth;
    gain = patch.gain * velocity;
    envelope.configure(sampleRate, kAttackSeconds, kHoldSeconds, 1.0f, patch.release);
    envelope.start();
}

float ModalVoice::next() noexcept
{
    double sum = 0.0;
    for (std::size_t mode = 0; mode < static_cast<std::size_t>(kModes); ++mode)
    {
        sum += amplitudes[mode] * dsp::sine(phases[mode]);
        phases[mode] = dsp::advance(phases[mode], increments[mode]);
        amplitudes[mode] *= decays[mode];
    }
    const float tremolo = 1.0f - tremoloDepth * 0.5f * (1.0f + static_cast<float>(dsp::sine(tremoloPhase)));
    tremoloPhase = dsp::advance(tremoloPhase, tremoloIncrement);
    return static_cast<float>(sum) * tremolo * envelope.next() * gain;
}
}
