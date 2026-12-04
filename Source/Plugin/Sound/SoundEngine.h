#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Core/Parts/PartSettings.h"
#include "Core/Performance/NoteTracker.h"
#include "Plugin/Sound/EffectsBus.h"
#include "Plugin/Sound/SoundSettings.h"
#include "Plugin/Sound/SynthVoice.h"

namespace arpe
{
inline constexpr int kMainOutput = -1;

struct OutputLayout
{
    int mainChannels = 0;
    std::array<int, kPartCount> partChannels{kMainOutput, kMainOutput, kMainOutput,
                                             kMainOutput, kMainOutput, kMainOutput};

    static OutputLayout mainOnly(int channels) noexcept
    {
        OutputLayout layout;
        layout.mainChannels = channels;
        return layout;
    }
};

class SoundEngine
{
public:
    static constexpr int kVoiceCount = 64;
    static constexpr int kSliceSamples = 256;

    SoundEngine() : slots(kVoiceCount) {}

    void prepare(double sampleRate);
    void configure(const SoundSettings& settings, const PartSettingsSet& parts, double samplesPerQuarter) noexcept;
    void releaseAll() noexcept;
    void releasePart(PartId part) noexcept;
    void reset() noexcept;

    void render(juce::AudioBuffer<float>& buffer, const MidiNoteMessages& messages) noexcept;
    void render(juce::AudioBuffer<float>& buffer, const MidiNoteMessages& messages,
                const OutputLayout& outputs) noexcept;

    int activeVoices() const noexcept;
    float takeLevel(PartId part) noexcept;
    bool isSounding(int channel, int note) const noexcept;

private:
    struct Slot
    {
        SynthVoice voice;
        PartId part = PartId::Voices;
        int channel = 0;
        int note = 0;
        bool held = false;
        std::uint64_t order = 0;
    };

    struct PartMix
    {
        InstrumentId instrument = InstrumentId::ClassicPreview;
        MixGains gains{};
    };

    using Slice = std::array<float, kSliceSamples>;

    void handle(const MidiNoteMessage& message) noexcept;
    void startVoice(const MidiNoteMessage& message) noexcept;
    void releaseVoice(const MidiNoteMessage& message) noexcept;
    Slot& slotFor(PartId part) noexcept;
    void renderSpan(int start, int end) noexcept;
    void clearSlice() noexcept;
    void writeSlice(juce::AudioBuffer<float>& buffer, int offset, int length) noexcept;
    void writeParts(juce::AudioBuffer<float>& buffer, int offset, int length) noexcept;
    void publishLevels() noexcept;
    bool hasOwnOutput(std::size_t part) const noexcept { return layout.partChannels[part] != kMainOutput; }

    std::vector<Slot> slots;
    std::array<PartMix, kPartCount> mixes{};
    std::array<float, kPartCount> blockPeaks{};
    std::array<std::atomic<float>, kPartCount> levels{};
    Slice left{};
    Slice right{};
    Slice reverbSend{};
    Slice delaySend{};
    std::array<Slice, kPartCount> partLeft{};
    std::array<Slice, kPartCount> partRight{};
    OutputLayout layout{};
    EffectsBus effects;
    double sampleRate = 44100.0;
    float brightness = 0.6f;
    float masterGain = 1.0f;
    bool enabled = true;
    std::uint64_t nextOrder = 0;
};
}
