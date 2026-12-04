#include "Plugin/Sound/DrumVoice.h"

#include "Core/Band/GrooveLibrary.h"

namespace arpe
{
namespace
{
struct DrumPatch
{
    double startRatio;
    double endRatio;
    double sweepSeconds;
    double toneSeconds;
    float toneLevel;
    double noiseSeconds;
    float noiseLevel;
    double highPass;
    double lowPass;
    float metalLevel;
    int bursts;
    float gain;
};

constexpr double kKickBase = 50.0;
constexpr double kSnareBase = 180.0;
constexpr double kRimBase = 800.0;
constexpr double kBurstSeconds = 0.011;
constexpr float kBurstPeak = 1.0f;
constexpr float kBurstFloor = 0.2f;
constexpr double kHatTop = 16000.0;
constexpr float kBrightnessFloor = 0.5f;
constexpr std::array<double, DrumVoice::kMetalPartials> kMetalFrequencies{205.3, 304.4, 369.6, 522.7, 540.0, 800.0};
constexpr double kMetalScale = 2.0;

constexpr DrumPatch kKick{3.0, 1.0, 0.04, 0.6, 1.0f, 0.03, 0.3f, 1000.0, 8000.0, 0.0f, 0, 0.9f};
constexpr DrumPatch kSnare{1.22, 1.0, 0.02, 0.3, 0.5f, 0.4, 0.8f, 1500.0, 9000.0, 0.0f, 0, 0.6f};
constexpr DrumPatch kRim{1.12, 1.0, 0.005, 0.1, 0.6f, 0.05, 0.4f, 3000.0, 12000.0, 0.0f, 0, 0.5f};
constexpr DrumPatch kClap{1.0, 1.0, 0.01, 0.01, 0.0f, 0.45, 1.0f, 1000.0, 5000.0, 0.0f, 3, 0.5f};
constexpr DrumPatch kClosedHat{1.0, 1.0, 0.01, 0.01, 0.0f, 0.15, 1.0f, 7000.0, kHatTop, 0.4f, 0, 0.35f};
constexpr DrumPatch kOpenHat{1.0, 1.0, 0.01, 0.01, 0.0f, 1.0, 1.0f, 7000.0, kHatTop, 0.4f, 0, 0.3f};
constexpr DrumPatch kTom{1.5, 1.0, 0.05, 0.9, 1.0f, 0.1, 0.2f, 1000.0, 6000.0, 0.0f, 0, 0.7f};
constexpr DrumPatch kCrash{1.0, 1.0, 0.01, 0.01, 0.0f, 3.5, 1.0f, 4000.0, 14000.0, 0.5f, 0, 0.35f};
constexpr DrumPatch kRide{1.0, 1.0, 0.01, 0.01, 0.0f, 2.5, 0.4f, 6000.0, 14000.0, 0.8f, 0, 0.3f};
constexpr DrumPatch kShaker{1.0, 1.0, 0.01, 0.01, 0.0f, 0.18, 1.0f, 6000.0, 12000.0, 0.0f, 0, 0.3f};
constexpr DrumPatch kPercussion{1.2, 1.0, 0.01, 0.5, 1.0f, 0.05, 0.2f, 2000.0, 8000.0, 0.0f, 0, 0.5f};

const DrumPatch& patchOf(DrumSound sound) noexcept
{
    switch (sound)
    {
    case DrumSound::Kick:
        return kKick;
    case DrumSound::Snare:
        return kSnare;
    case DrumSound::Rim:
        return kRim;
    case DrumSound::Clap:
        return kClap;
    case DrumSound::ClosedHat:
        return kClosedHat;
    case DrumSound::OpenHat:
        return kOpenHat;
    case DrumSound::Tom:
        return kTom;
    case DrumSound::Crash:
        return kCrash;
    case DrumSound::Ride:
        return kRide;
    case DrumSound::Shaker:
        return kShaker;
    case DrumSound::Percussion:
        break;
    }
    return kPercussion;
}

double baseFrequency(DrumSound sound, int note) noexcept
{
    switch (sound)
    {
    case DrumSound::Kick:
        return kKickBase;
    case DrumSound::Snare:
        return kSnareBase;
    case DrumSound::Rim:
        return kRimBase;
    default:
        break;
    }
    return dsp::frequencyOf(note);
}
}

DrumSound DrumVoice::soundOf(int note) noexcept
{
    switch (note)
    {
    case GmDrum::kAcousticKick:
    case GmDrum::kKick:
        return DrumSound::Kick;
    case GmDrum::kSideStick:
        return DrumSound::Rim;
    case GmDrum::kSnare:
    case GmDrum::kElectricSnare:
        return DrumSound::Snare;
    case GmDrum::kClap:
        return DrumSound::Clap;
    case GmDrum::kClosedHat:
    case GmDrum::kPedalHat:
        return DrumSound::ClosedHat;
    case GmDrum::kOpenHat:
        return DrumSound::OpenHat;
    case GmDrum::kLowFloorTom:
    case GmDrum::kHighFloorTom:
    case GmDrum::kLowTom:
    case GmDrum::kLowMidTom:
    case GmDrum::kHighMidTom:
    case GmDrum::kHighTom:
        return DrumSound::Tom;
    case GmDrum::kCrash:
    case GmDrum::kChinese:
    case GmDrum::kSplash:
    case GmDrum::kSecondCrash:
        return DrumSound::Crash;
    case GmDrum::kRide:
    case GmDrum::kRideBell:
    case GmDrum::kSecondRide:
        return DrumSound::Ride;
    case GmDrum::kCabasa:
    case GmDrum::kShaker:
        return DrumSound::Shaker;
    default:
        break;
    }
    return DrumSound::Percussion;
}

void DrumVoice::start(int note, float velocity, double rate, float brightness, std::uint32_t seed) noexcept
{
    const DrumSound sound = soundOf(note);
    const DrumPatch& patch = patchOf(sound);
    sampleRate = rate;
    const double base = baseFrequency(sound, note);
    startFrequency = std::min(base * patch.startRatio, dsp::kHighestRatio * sampleRate);
    endFrequency = std::min(base * patch.endRatio, dsp::kHighestRatio * sampleRate);
    phase = 0.0;
    sweep = 1.0f;
    sweepDecay = dsp::decayCoefficient(patch.sweepSeconds, sampleRate);
    tone = patch.toneLevel;
    toneDecay = dsp::ringCoefficient(patch.toneSeconds, sampleRate);
    noiseLevel = patch.noiseLevel;
    noiseDecay = dsp::ringCoefficient(patch.noiseSeconds, sampleRate);
    metal = patch.metalLevel;
    bursts = patch.bursts;
    burstSamples = static_cast<int>(kBurstSeconds * sampleRate);
    age = 0;
    for (std::size_t partial = 0; partial < metalPhases.size(); ++partial)
    {
        metalPhases[partial] = 0.0;
        metalIncrements[partial] = std::min(kMetalFrequencies[partial] * kMetalScale / sampleRate, dsp::kHighestRatio);
    }
    noise.seed(seed);
    highPass.reset();
    lowPass.reset();
    highPass.setCoefficient(dsp::onePoleCoefficient(patch.highPass, sampleRate));
    lowPass.setCoefficient(dsp::onePoleCoefficient(patch.lowPass * (kBrightnessFloor + brightness), sampleRate));
    gain = patch.gain * velocity;
    level = 1.0f;
}

float DrumVoice::next() noexcept
{
    const double frequency = endFrequency + (startFrequency - endFrequency) * sweep;
    const float body = tone * static_cast<float>(dsp::sine(phase));
    phase = dsp::advance(phase, frequency / sampleRate);
    sweep *= sweepDecay;

    float metallic = 0.0f;
    if (metal > 0.0f)
    {
        double sum = 0.0;
        for (std::size_t partial = 0; partial < metalPhases.size(); ++partial)
        {
            sum += dsp::square(metalPhases[partial], metalIncrements[partial]);
            metalPhases[partial] = dsp::advance(metalPhases[partial], metalIncrements[partial]);
        }
        metallic = metal * static_cast<float>(sum / kMetalPartials);
    }

    float noiseEnvelope = noiseLevel;
    if (bursts > 0 && age < bursts * burstSamples)
        noiseEnvelope = (age % burstSamples) < burstSamples / 2 ? kBurstPeak : kBurstFloor;
    const float hiss = lowPass.lowPass(highPass.highPass(noise.next() + metallic)) * noiseEnvelope;

    tone *= toneDecay;
    noiseLevel *= noiseDecay;
    ++age;
    level = std::max(tone, noiseLevel);
    return (body + hiss) * gain;
}
}
