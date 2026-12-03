#pragma once

#include <array>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Core/Performance/NoteTracker.h"

namespace arpe
{
class PreviewSynth
{
public:
    static constexpr int kVoiceCount = 24;

    PreviewSynth() noexcept { prepare(sampleRate); }

    void prepare(double newSampleRate) noexcept;
    void setEnabled(bool shouldBeEnabled) noexcept;
    void setTone(float newTone) noexcept;
    void setOutputGain(float newGain) noexcept;
    void releaseAll() noexcept;
    void reset() noexcept;

    void render(juce::AudioBuffer<float>& buffer, const MidiNoteMessages& messages) noexcept;

    int activeVoices() const noexcept;
    bool isSounding(int channel, int note) const noexcept;

private:
    enum class Stage : std::uint8_t
    {
        Idle,
        Attack,
        Decay,
        Sustain,
        Release
    };

    struct Voice
    {
        Stage stage = Stage::Idle;
        int channel = 0;
        int note = 0;
        NoteSource source = NoteSource::Voices;
        float velocity = 0.0f;
        double sawPhase = 0.0;
        double sinePhase = 0.0;
        double increment = 0.0;
        float level = 0.0f;
        float releaseStep = 0.0f;
        float filterState = 0.0f;
        float sawMix = 0.0f;
        float sineMix = 0.0f;
        float filterCoefficient = 0.0f;
        std::uint64_t startOrder = 0;
    };

    void handle(const MidiNoteMessage& message) noexcept;
    void startVoice(const MidiNoteMessage& message) noexcept;
    void releaseVoice(int channel, int note) noexcept;
    void beginRelease(Voice& voice) const noexcept;
    Voice& voiceToUse() noexcept;
    void renderSpan(float* output, int start, int end) noexcept;
    float nextSample(Voice& voice) noexcept;
    void advanceEnvelope(Voice& voice) noexcept;
    float cutoffCoefficient(NoteSource source) const noexcept;

    std::array<Voice, kVoiceCount> voices{};
    double sampleRate = 44100.0;
    float tone = 0.6f;
    float outputGain = 1.0f;
    bool enabled = true;
    float attackStep = 0.0f;
    float decayStep = 0.0f;
    float releaseSamples = 1.0f;
    std::uint64_t nextOrder = 0;
};
}
