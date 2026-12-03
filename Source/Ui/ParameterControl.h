#pragma once

#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace arpe
{
juce::String noteName(int note);

class ParameterControl final : public juce::Component
{
public:
    enum class Kind
    {
        Knob,
        Choice,
        Toggle
    };

    static constexpr int kKnobWidth = 92;
    static constexpr int kKnobHeight = 104;
    static constexpr int kChoiceHeight = 52;
    static constexpr int kToggleHeight = 34;

    ParameterControl(juce::AudioProcessorValueTreeState& state, const juce::String& parameterId,
                     juce::Colour labelColour);
    ~ParameterControl() override;

    Kind kind() const noexcept { return controlKind; }
    int preferredHeight() const noexcept;
    juce::Component& control() noexcept;

    void resized() override;

    static void describe(juce::Component& component, const juce::String& title, const juce::String& tooltip);

private:
    void createKnob(juce::AudioProcessorValueTreeState& state, juce::RangedAudioParameter& parameter);
    void createChoice(juce::AudioProcessorValueTreeState& state, juce::AudioParameterChoice& parameter);
    void createToggle(juce::AudioProcessorValueTreeState& state, juce::RangedAudioParameter& parameter);

    Kind controlKind = Kind::Knob;
    juce::Label label;
    std::unique_ptr<juce::Slider> knob;
    std::unique_ptr<juce::ComboBox> choice;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> knobAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> choiceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ParameterControl)
};
}
