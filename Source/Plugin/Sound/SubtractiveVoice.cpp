#include "Plugin/Sound/SubtractiveVoice.h"

namespace arpe
{
namespace
{
struct Adsr
{
    double attack;
    double decay;
    float sustain;
    double release;
};

struct SubtractivePatch
{
    std::array<Wave, 2> waves;
    int oscillators;
    double spreadCents;
    float chorusDepth;
    double chorusRate;
    float vibratoDepth;
    double vibratoRate;
    double vibratoDelay;
    float subLevel;
    float noiseLevel;
    double noiseCutoff;
    double cutoff;
    double keyTrack;
    double filterAmount;
    Adsr filter;
    Adsr amplitude;
    float gain;
    bool toneCutoff;
};

constexpr Adsr kFlatFilter{0.001, 0.1, 1.0f, 0.1};

constexpr SubtractivePatch kWarmPad{{Wave::Saw, Wave::Saw}, 3, 14.0, 0.0f, 0.0, 0.0f, 0.0, 0.0, 0.0f, 0.0f, 0.0,
                                    500.0, 0.5, 1200.0, {1.2, 1.5, 0.6f, 1.2}, {0.6, 1.0, 0.8f, 1.2}, 0.22f, false};
constexpr SubtractivePatch kStringEnsemble{{Wave::Saw, Wave::Saw}, 7, 20.0, 0.003f, 0.6, 0.0f, 0.0, 0.0, 0.0f, 0.0f,
                                           0.0, 1800.0, 1.0, 0.0, kFlatFilter, {0.35, 1.0, 0.85f, 0.6}, 0.12f, false};
constexpr SubtractivePatch kBrassSection{{Wave::Saw, Wave::Saw}, 2, 8.0, 0.0f, 0.0, 0.0f, 0.0, 0.0, 0.0f, 0.0f, 0.0,
                                         400.0, 0.5, 3000.0, {0.08, 0.4, 0.4f, 0.2}, {0.03, 0.3, 0.8f, 0.2}, 0.25f, false};
constexpr SubtractivePatch kMellowLead{{Wave::Triangle, Wave::Triangle}, 1, 0.0, 0.0f, 0.0, 0.006f, 5.5, 0.35, 0.0f,
                                       0.0f, 0.0, 4000.0, 1.0, 0.0, kFlatFilter, {0.01, 0.3, 0.85f, 0.15}, 0.4f, false};
constexpr SubtractivePatch kSawLead{{Wave::Saw, Wave::Saw}, 2, 6.0, 0.0f, 0.0, 0.004f, 5.0, 0.4, 0.0f, 0.0f, 0.0,
                                    2500.0, 1.0, 2000.0, {0.005, 0.3, 0.5f, 0.12}, {0.005, 0.2, 0.8f, 0.12}, 0.22f, false};
constexpr SubtractivePatch kBreathFlute{{Wave::Sine, Wave::Sine}, 1, 0.0, 0.0f, 0.0, 0.004f, 5.0, 0.5, 0.0f, 0.12f,
                                        3000.0, 5000.0, 1.0, 0.0, kFlatFilter, {0.06, 0.2, 0.85f, 0.15}, 0.4f, false};
constexpr SubtractivePatch kSynthBass{{Wave::Saw, Wave::Square}, 2, 0.0, 0.0f, 0.0, 0.0f, 0.0, 0.0, 0.0f, 0.0f, 0.0,
                                      200.0, 0.5, 1800.0, {0.001, 0.25, 0.2f, 0.08}, {0.003, 0.4, 0.7f, 0.08}, 0.3f, false};
constexpr SubtractivePatch kSubBass{{Wave::Sine, Wave::Sine}, 1, 0.0, 0.0f, 0.0, 0.0f, 0.0, 0.0, 0.0f, 0.0f, 0.0,
                                    8000.0, 0.0, 0.0, kFlatFilter, {0.005, 0.3, 0.9f, 0.1}, 0.5f, false};
constexpr SubtractivePatch kClassicPreview{{Wave::Saw, Wave::Saw}, 1, 0.0, 0.0f, 0.0, 0.0f, 0.0, 0.0, 0.45f, 0.0f, 0.0,
                                           300.0, 0.0, 0.0, kFlatFilter, {0.005, 0.12, 0.6f, 0.18}, 0.25f, true};

constexpr double kChorusOffset = 0.37;
constexpr double kSubRatio = 0.5;
constexpr float kPrimaryLevel = 0.55f;
constexpr double kToneCutoffRange = 40.0;
constexpr float kBrightnessFloor = 0.5f;
constexpr std::uint32_t kFilterUpdateMask = 31;

const SubtractivePatch& patchOf(InstrumentId instrument) noexcept
{
    switch (instrument)
    {
    case InstrumentId::WarmPad:
        return kWarmPad;
    case InstrumentId::StringEnsemble:
        return kStringEnsemble;
    case InstrumentId::BrassSection:
        return kBrassSection;
    case InstrumentId::SawLead:
        return kSawLead;
    case InstrumentId::BreathFlute:
        return kBreathFlute;
    case InstrumentId::SynthBass:
        return kSynthBass;
    case InstrumentId::SubBass:
        return kSubBass;
    case InstrumentId::ClassicPreview:
        return kClassicPreview;
    default:
        break;
    }
    return kMellowLead;
}

double waveValue(Wave wave, double phase, double increment) noexcept
{
    switch (wave)
    {
    case Wave::Saw:
        return dsp::saw(phase, increment);
    case Wave::Square:
        return dsp::square(phase, increment);
    case Wave::Triangle:
        return dsp::triangle(phase);
    case Wave::Sine:
        break;
    }
    return dsp::sine(phase);
}
}

void SubtractiveVoice::start(InstrumentId instrument, int note, float velocity, double rate, float brightness,
                             std::uint32_t seed) noexcept
{
    const SubtractivePatch& patch = patchOf(instrument);
    sampleRate = rate;
    const double frequency = dsp::frequencyOf(note);
    oscillatorCount = patch.oscillators;
    for (int oscillator = 0; oscillator < oscillatorCount; ++oscillator)
    {
        const auto index = static_cast<std::size_t>(oscillator);
        const double position = oscillatorCount > 1 ? static_cast<double>(oscillator) / (oscillatorCount - 1) - 0.5 : 0.0;
        increments[index] = std::min(frequency * dsp::ratioOfCents(2.0 * position * patch.spreadCents) / sampleRate,
                                     dsp::kHighestRatio);
        phases[index] = dsp::wrap(kChorusOffset * oscillator);
        waves[index] = patch.waves[index % patch.waves.size()];
    }
    subPhase = 0.0;
    lfoPhase = 0.0;
    lfoIncrement = patch.chorusRate / sampleRate;
    vibratoPhase = 0.0;
    vibratoIncrement = patch.vibratoRate / sampleRate;
    chorusDepth = patch.chorusDepth;
    vibratoDepth = patch.vibratoDepth;
    vibratoDelaySamples = static_cast<std::uint32_t>(patch.vibratoDelay * sampleRate);
    age = 0;
    subLevel = patch.subLevel;
    noiseLevel = patch.noiseLevel;
    oscillatorGain = (patch.subLevel > 0.0f ? kPrimaryLevel : 1.0f) / static_cast<float>(oscillatorCount);
    const double colour = patch.toneCutoff ? std::pow(kToneCutoffRange, static_cast<double>(brightness))
                                           : kBrightnessFloor + brightness;
    cutoff = (patch.cutoff + patch.keyTrack * frequency) * colour;
    filterAmount = patch.filterAmount * colour * velocity;
    noise.seed(seed);
    noiseFilter.reset();
    noiseFilter.setCoefficient(dsp::onePoleCoefficient(patch.noiseCutoff, sampleRate));
    firstPole.reset();
    secondPole.reset();
    gain = patch.gain * velocity;
    envelope.configure(sampleRate, patch.amplitude.attack, patch.amplitude.decay, patch.amplitude.sustain,
                       patch.amplitude.release);
    filterEnvelope.configure(sampleRate, patch.filter.attack, patch.filter.decay, patch.filter.sustain,
                             patch.filter.release);
    envelope.start();
    filterEnvelope.start();
    updateFilter();
}

void SubtractiveVoice::updateFilter() noexcept
{
    const float coefficient = dsp::onePoleCoefficient(cutoff + filterAmount * filterEnvelope.value(), sampleRate);
    firstPole.setCoefficient(coefficient);
    secondPole.setCoefficient(coefficient);
}

float SubtractiveVoice::next() noexcept
{
    const double chorus = chorusDepth > 0.0f ? chorusDepth * dsp::sine(lfoPhase) : 0.0;
    const double vibrato = age >= vibratoDelaySamples && vibratoDepth > 0.0f ? vibratoDepth * dsp::sine(vibratoPhase)
                                                                             : 0.0;
    double sum = 0.0;
    for (std::size_t oscillator = 0; oscillator < static_cast<std::size_t>(oscillatorCount); ++oscillator)
    {
        const double spread = oscillator % 2 == 0 ? chorus : -chorus;
        const double increment = increments[oscillator] * (1.0 + spread + vibrato);
        sum += waveValue(waves[oscillator], phases[oscillator], increment);
        phases[oscillator] = dsp::advance(phases[oscillator], increment);
    }
    float signal = static_cast<float>(sum) * oscillatorGain;
    if (subLevel > 0.0f)
    {
        signal += subLevel * static_cast<float>(dsp::sine(subPhase));
        subPhase = dsp::advance(subPhase, increments[0] * kSubRatio);
    }
    if (noiseLevel > 0.0f)
        signal += noiseLevel * noiseFilter.lowPass(noise.next());

    lfoPhase = dsp::advance(lfoPhase, lfoIncrement);
    vibratoPhase = dsp::advance(vibratoPhase, vibratoIncrement);
    filterEnvelope.next();
    if ((age & kFilterUpdateMask) == 0)
        updateFilter();
    ++age;
    return secondPole.lowPass(firstPole.lowPass(signal)) * envelope.next() * gain;
}
}
