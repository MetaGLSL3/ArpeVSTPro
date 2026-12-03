#pragma once

#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Ui/ParameterControl.h"

namespace arpe
{
class MetalLookAndFeel;

class ParameterSection final : public juce::Component
{
public:
    ParameterSection(juce::AudioProcessorValueTreeState& state, const juce::StringArray& parameterIds,
                     MetalLookAndFeel& theme);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    MetalLookAndFeel& lookAndFeel;
    std::vector<std::unique_ptr<ParameterControl>> controls;
};

class ControlPanel final : public juce::Component
{
public:
    ControlPanel(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme);

    void paint(juce::Graphics& g) override;
    void resized() override;

    static juce::StringArray harmonyParameters();
    static juce::StringArray arpParameters();
    static juce::StringArray improvParameters();
    static juce::StringArray outputParameters();

    juce::TabbedComponent& tabbedComponent() noexcept { return tabs; }

private:
    MetalLookAndFeel& lookAndFeel;
    juce::TabbedComponent tabs{juce::TabbedButtonBar::TabsAtTop};
};
}
