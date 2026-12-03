#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace arpe
{
class PluginProcessor;

class PluginEditor final : public juce::AudioProcessorEditor
{
public:
    static constexpr int kDefaultWidth = 1280;
    static constexpr int kDefaultHeight = 800;

    explicit PluginEditor(PluginProcessor& processor);

    void paint(juce::Graphics& graphics) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
}
