#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Parts/PartSettings.h"

namespace arpe
{
struct HostedSlotView
{
    bool loaded = false;
    bool bypassed = false;
    juce::String name;
    juce::String error;
};

class HostedInstrumentRack final : private juce::Timer
{
public:
    static const juce::Identifier sectionType;

    HostedInstrumentRack();
    ~HostedInstrumentRack() override;

    void prepare(double sampleRate, int blockSize);
    bool load(PartId part, const juce::PluginDescription& description);
    void remove(PartId part);
    void setBypassed(PartId part, bool shouldBypass);
    void openEditor(PartId part);
    void closeEditor(PartId part);
    bool editorOpen(PartId part) const noexcept;
    HostedSlotView view(PartId part) const;
    juce::AudioPluginInstance* instance(PartId part) const noexcept;
    juce::AudioPluginFormatManager& formats() noexcept { return formatManager; }

    juce::ValueTree save() const;
    void restore(const juce::ValueTree& section);

    void beginBlock() noexcept;
    void endBlock() noexcept;
    bool replacesInternal(PartId part) const noexcept;
    void addMessage(PartId part, const std::uint8_t* bytes, int size, int sampleOffset) noexcept;
    void render(float* const* main, int mainChannels, int numSamples, const PartSettingsSet& parts,
                float masterGain) noexcept;

private:
    struct Hosted
    {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::PluginDescription description;
        juce::AudioBuffer<float> audio;
        juce::MidiBuffer midi;
        std::atomic<bool> bypassed{false};
        bool wasBypassed = false;
    };

    struct Retired
    {
        std::unique_ptr<Hosted> hosted;
        std::uint64_t epoch = 0;
    };

    void timerCallback() override;
    void publish(std::size_t part, std::unique_ptr<Hosted> hosted);
    void retireUnused();
    void prepareHosted(Hosted& hosted) const;
    void silence(Hosted& hosted) noexcept;

    juce::AudioPluginFormatManager formatManager;
    std::array<std::atomic<Hosted*>, kPartCount> active{};
    std::array<std::unique_ptr<Hosted>, kPartCount> owned{};
    std::array<juce::String, kPartCount> errors{};
    std::array<std::unique_ptr<juce::DocumentWindow>, kPartCount> editors{};
    std::vector<Retired> retired;
    std::atomic<std::uint64_t> epoch{0};
    juce::CriticalSection prepareLock;
    double sampleRate = 44100.0;
    int blockSize = 512;
};
}
