#include "Plugin/PreviewSynth.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace arpe
{
namespace
{
constexpr double kTwoPi = 6.283185307179586476925286766559;
constexpr double kReferenceFrequency = 440.0;
constexpr int kReferenceNote = 69;
constexpr double kSemitonesPerOctave = 12.0;
constexpr double kSubOctaveRatio = 0.5;
constexpr float kAttackSeconds = 0.005f;
constexpr float kDecaySeconds = 0.120f;
constexpr float kSustainLevel = 0.6f;
constexpr float kReleaseSeconds = 0.180f;
constexpr float kFullLevel = 1.0f;
constexpr float kMaximumVelocity = 127.0f;
constexpr float kVoiceGain = 0.25f;
constexpr float kMinimumReleaseLevel = 1.0e-3f;
constexpr double kLowestCutoff = 300.0;
constexpr double kCutoffRange = 40.0;
constexpr double kHighestCutoffRatio = 0.45;

struct Timbre
{
    float sawMix;
    float sineMix;
    double brightness;
};

constexpr Timbre kSoftTimbre{0.25f, 0.75f, 0.6};
constexpr Timbre kBrightTimbre{0.8f, 0.2f, 1.5};
constexpr Timbre kMediumTimbre{0.55f, 0.45f, 1.0};

const Timbre& timbreOf(NoteSource source) noexcept
{
    switch (source)
    {
    case NoteSource::Arpeggio:
        return kBrightTimbre;
    case NoteSource::Improvisation:
        return kMediumTimbre;
    case NoteSource::Voices:
        break;
    }
    return kSoftTimbre;
}

double polyBlep(double phase, double increment) noexcept
{
    if (phase < increment)
    {
        const double t = phase / increment;
        return t + t - t * t - 1.0;
    }
    if (phase > 1.0 - increment)
    {
        const double t = (phase - 1.0) / increment;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}

double wrapPhase(double phase) noexcept
{
    return phase >= 1.0 ? phase - 1.0 : phase;
}
}

void PreviewSynth::prepare(double newSampleRate) noexcept
{
    if (newSampleRate > 0.0)
        sampleRate = newSampleRate;

    const auto rate = static_cast<float>(sampleRate);
    attackStep = kFullLevel / std::max(1.0f, kAttackSeconds * rate);
    decayStep = (kFullLevel - kSustainLevel) / std::max(1.0f, kDecaySeconds * rate);
    releaseSamples = std::max(1.0f, kReleaseSeconds * rate);
    reset();
}

void PreviewSynth::setEnabled(bool shouldBeEnabled) noexcept
{
    if (!shouldBeEnabled && enabled)
        reset();
    enabled = shouldBeEnabled;
}

void PreviewSynth::setTone(float newTone) noexcept
{
    tone = std::clamp(newTone, 0.0f, 1.0f);
}

void PreviewSynth::setOutputGain(float newGain) noexcept
{
    outputGain = std::max(0.0f, newGain);
}

void PreviewSynth::beginRelease(Voice& voice) const noexcept
{
    voice.stage = Stage::Release;
    voice.releaseStep = std::max(voice.level, kMinimumReleaseLevel) / releaseSamples;
}

void PreviewSynth::releaseAll() noexcept
{
    for (auto& voice : voices)
        if (voice.stage != Stage::Idle && voice.stage != Stage::Release)
        {
            beginRelease(voice);
        }
}

void PreviewSynth::reset() noexcept
{
    for (auto& voice : voices)
        voice = Voice{};
}

int PreviewSynth::activeVoices() const noexcept
{
    return static_cast<int>(
        std::count_if(voices.begin(), voices.end(), [](const Voice& voice) { return voice.stage != Stage::Idle; }));
}

bool PreviewSynth::isSounding(int channel, int note) const noexcept
{
    return std::any_of(voices.begin(), voices.end(), [channel, note](const Voice& voice) {
        return voice.stage != Stage::Idle && voice.channel == channel && voice.note == note;
    });
}

float PreviewSynth::cutoffCoefficient(NoteSource source) const noexcept
{
    const double cutoff = std::min(kLowestCutoff * std::pow(kCutoffRange, static_cast<double>(tone)) *
                                       timbreOf(source).brightness,
                                   kHighestCutoffRatio * sampleRate);
    return static_cast<float>(1.0 - std::exp(-kTwoPi * cutoff / sampleRate));
}

PreviewSynth::Voice& PreviewSynth::voiceToUse() noexcept
{
    Voice* oldestReleasing = nullptr;
    Voice* oldest = &voices[0];

    for (auto& voice : voices)
    {
        if (voice.stage == Stage::Idle)
            return voice;
        if (voice.stage == Stage::Release && (oldestReleasing == nullptr || voice.startOrder < oldestReleasing->startOrder))
            oldestReleasing = &voice;
        if (voice.startOrder < oldest->startOrder)
            oldest = &voice;
    }

    return oldestReleasing != nullptr ? *oldestReleasing : *oldest;
}

void PreviewSynth::startVoice(const MidiNoteMessage& message) noexcept
{
    Voice& voice = voiceToUse();
    const Timbre& timbre = timbreOf(message.source);
    const double frequency =
        kReferenceFrequency * std::pow(2.0, (static_cast<double>(message.note) - kReferenceNote) / kSemitonesPerOctave);

    voice = Voice{};
    voice.stage = Stage::Attack;
    voice.channel = message.channel;
    voice.note = message.note;
    voice.source = message.source;
    voice.velocity = static_cast<float>(message.velocity) / kMaximumVelocity;
    voice.increment = std::min(frequency / sampleRate, kHighestCutoffRatio);
    voice.sawMix = timbre.sawMix;
    voice.sineMix = timbre.sineMix;
    voice.filterCoefficient = cutoffCoefficient(message.source);
    voice.startOrder = nextOrder++;
}

void PreviewSynth::releaseVoice(int channel, int note) noexcept
{
    for (auto& voice : voices)
    {
        const bool held = voice.stage != Stage::Idle && voice.stage != Stage::Release;
        if (held && voice.channel == channel && voice.note == note)
        {
            beginRelease(voice);
        }
    }
}

void PreviewSynth::handle(const MidiNoteMessage& message) noexcept
{
    if (message.isNoteOn && message.velocity > 0)
        startVoice(message);
    else
        releaseVoice(message.channel, message.note);
}

void PreviewSynth::advanceEnvelope(Voice& voice) noexcept
{
    switch (voice.stage)
    {
    case Stage::Attack:
        voice.level += attackStep;
        if (voice.level >= kFullLevel)
        {
            voice.level = kFullLevel;
            voice.stage = Stage::Decay;
        }
        break;
    case Stage::Decay:
        voice.level -= decayStep;
        if (voice.level <= kSustainLevel)
        {
            voice.level = kSustainLevel;
            voice.stage = Stage::Sustain;
        }
        break;
    case Stage::Release:
        voice.level -= voice.releaseStep;
        if (voice.level <= 0.0f)
            voice = Voice{};
        break;
    case Stage::Sustain:
    case Stage::Idle:
        break;
    }
}

float PreviewSynth::nextSample(Voice& voice) noexcept
{
    const double saw = 2.0 * voice.sawPhase - 1.0 - polyBlep(voice.sawPhase, voice.increment);
    const double sine = std::sin(kTwoPi * voice.sinePhase);
    const auto raw = static_cast<float>(voice.sawMix * saw + voice.sineMix * sine);

    voice.filterState += voice.filterCoefficient * (raw - voice.filterState);
    voice.sawPhase = wrapPhase(voice.sawPhase + voice.increment);
    voice.sinePhase = wrapPhase(voice.sinePhase + voice.increment * kSubOctaveRatio);

    const float sample = voice.filterState * voice.level * voice.velocity * kVoiceGain;
    advanceEnvelope(voice);
    return sample;
}

void PreviewSynth::renderSpan(float* output, int start, int end) noexcept
{
    for (auto& voice : voices)
    {
        if (voice.stage == Stage::Idle)
            continue;
        for (int sample = start; sample < end && voice.stage != Stage::Idle; ++sample)
            output[sample] += nextSample(voice);
    }
}

void PreviewSynth::render(juce::AudioBuffer<float>& buffer, const MidiNoteMessages& messages) noexcept
{
    const juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    buffer.clear();
    if (!enabled || numChannels == 0)
        return;

    float* const mono = buffer.getWritePointer(0);
    int position = 0;

    for (const auto& message : messages)
    {
        const int offset = std::clamp(message.sampleOffset, position, numSamples);
        renderSpan(mono, position, offset);
        handle(message);
        position = offset;
    }
    renderSpan(mono, position, numSamples);

    for (int sample = 0; sample < numSamples; ++sample)
        mono[sample] = std::tanh(mono[sample] * outputGain);

    for (int channel = 1; channel < numChannels; ++channel)
        std::copy(mono, mono + numSamples, buffer.getWritePointer(channel));
}
}
