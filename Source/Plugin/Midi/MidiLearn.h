#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

namespace arpe
{
struct ControllerEvent
{
    std::uint8_t channel = 0;
    std::uint8_t controller = 0;
    std::uint8_t value = 0;
};

struct MidiMapping
{
    juce::String parameterId;
    int channel = 1;
    int controller = 0;
};

class MidiLearn final : private juce::Timer
{
public:
    static constexpr int kQueueSize = 1024;
    static constexpr int kDispatchHz = 60;
    static constexpr int kHighestControllerValue = 127;
    static const juce::Identifier sectionType;

    explicit MidiLearn(juce::AudioProcessorValueTreeState& parameterState);
    ~MidiLearn() override;

    void push(int channel, int controller, int value) noexcept;
    void dispatchPending();

    void learn(const juce::String& parameterId);
    void cancelLearn();
    void forget(const juce::String& parameterId);
    juce::String learningParameter() const { return armed; }
    std::optional<MidiMapping> mappingOf(const juce::String& parameterId) const;
    const std::vector<MidiMapping>& mappings() const noexcept { return mapped; }

    juce::ValueTree save() const;
    void restore(const juce::ValueTree& section);

private:
    void timerCallback() override;
    void apply(const ControllerEvent& event);
    void assign(const ControllerEvent& event);
    void startDispatching();

    juce::AudioProcessorValueTreeState& state;
    juce::AbstractFifo fifo{kQueueSize};
    std::array<ControllerEvent, kQueueSize> events{};
    std::vector<MidiMapping> mapped;
    juce::String armed;
};
}
