#include "Ui/ParameterControl.h"

#include "Core/Theory/Note.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr int kNameLength = 64;
constexpr int kTextBoxWidth = 72;
constexpr int kTextBoxHeight = 18;
constexpr int kLabelHeight = 18;
constexpr int kChoiceBoxHeight = 28;
constexpr int kCellPadding = 3;
constexpr int kNotesPerOctave = 12;
constexpr int kOctaveOffset = 1;
constexpr double kFineSensitivity = 0.2;
constexpr int kVelocityThreshold = 1;
constexpr double kVelocityOffset = 0.0;
constexpr float kLabelFontHeight = 14.0f;
}

juce::String noteName(int note)
{
    const int pitchClass = ((note % kNotesPerOctave) + kNotesPerOctave) % kNotesPerOctave;
    const int octave = (note - pitchClass) / kNotesPerOctave - kOctaveOffset;
    return juce::String(std::string(pitchClassName(pitchClass))) + juce::String(octave);
}

void ParameterControl::describe(juce::Component& component, const juce::String& title, const juce::String& tooltip)
{
    component.setTitle(title);
    component.setDescription(tooltip);
    component.setWantsKeyboardFocus(true);
    if (auto* client = dynamic_cast<juce::SettableTooltipClient*>(&component))
        client->setTooltip(tooltip);
}

ParameterControl::ParameterControl(juce::AudioProcessorValueTreeState& state, const juce::String& parameterId,
                                   juce::Colour labelColour)
{
    auto* parameter = state.getParameter(parameterId);
    jassert(parameter != nullptr);
    setComponentID(parameterId + ".cell");
    setTitle(parameter->getName(kNameLength));

    label.setText(parameter->getName(kNameLength), juce::dontSendNotification);
    label.setJustificationType(juce::Justification::centred);
    label.setColour(juce::Label::textColourId, labelColour);
    label.setFont(juce::Font(juce::FontOptions(kLabelFontHeight)));
    label.setInterceptsMouseClicks(false, false);

    if (dynamic_cast<juce::AudioParameterBool*>(parameter) != nullptr)
        createToggle(state, *parameter);
    else if (auto* choiceParameter = dynamic_cast<juce::AudioParameterChoice*>(parameter))
        createChoice(state, *choiceParameter);
    else
        createKnob(state, *parameter);

    control().setComponentID(parameterId);
}

ParameterControl::~ParameterControl()
{
    knobAttachment.reset();
    choiceAttachment.reset();
    toggleAttachment.reset();
}

juce::Component& ParameterControl::control() noexcept
{
    if (knob != nullptr)
        return *knob;
    if (choice != nullptr)
        return *choice;
    return *toggle;
}

int ParameterControl::preferredHeight() const noexcept
{
    switch (controlKind)
    {
    case Kind::Choice:
        return kChoiceHeight;
    case Kind::Toggle:
        return kToggleHeight;
    case Kind::Knob:
        break;
    }
    return kKnobHeight;
}

void ParameterControl::createKnob(juce::AudioProcessorValueTreeState& state, juce::RangedAudioParameter& parameter)
{
    controlKind = Kind::Knob;
    knob = std::make_unique<juce::Slider>();
    MetalLookAndFeel::configureRotary(*knob);
    knob->setTextBoxStyle(juce::Slider::TextBoxBelow, false, kTextBoxWidth, kTextBoxHeight);
    knob->setScrollWheelEnabled(true);
    knob->setVelocityModeParameters(kFineSensitivity, kVelocityThreshold, kVelocityOffset, true,
                                    juce::ModifierKeys::shiftModifier);

    const auto name = parameter.getName(kNameLength);
    const auto range = parameter.getNormalisableRange();
    const auto unit = parameter.getLabel();
    describe(*knob, name,
             name + ": " + juce::String(range.start) + " to " + juce::String(range.end) +
                 (unit.isEmpty() ? juce::String{} : " " + unit) +
                 ". Double-click resets, Shift-drag adjusts finely.");

    addAndMakeVisible(label);
    addAndMakeVisible(*knob);
    knobAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, parameter.getParameterID(), *knob);
    knob->setDoubleClickReturnValue(true, static_cast<double>(parameter.convertFrom0to1(parameter.getDefaultValue())));
}

void ParameterControl::createChoice(juce::AudioProcessorValueTreeState& state, juce::AudioParameterChoice& parameter)
{
    controlKind = Kind::Choice;
    choice = std::make_unique<juce::ComboBox>();
    choice->addItemList(parameter.choices, 1);

    const auto name = parameter.getName(kNameLength);
    describe(*choice, name, name + ": " + parameter.choices.joinIntoString(", "));

    addAndMakeVisible(label);
    addAndMakeVisible(*choice);
    choiceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        state, parameter.getParameterID(), *choice);
}

void ParameterControl::createToggle(juce::AudioProcessorValueTreeState& state, juce::RangedAudioParameter& parameter)
{
    controlKind = Kind::Toggle;
    const auto name = parameter.getName(kNameLength);
    toggle = std::make_unique<juce::ToggleButton>(name);
    describe(*toggle, name, name + ": on or off");

    addAndMakeVisible(*toggle);
    toggleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        state, parameter.getParameterID(), *toggle);
}

void ParameterControl::resized()
{
    auto area = getLocalBounds().reduced(kCellPadding);
    switch (controlKind)
    {
    case Kind::Toggle:
        toggle->setBounds(area);
        break;
    case Kind::Choice:
        label.setBounds(area.removeFromTop(kLabelHeight));
        choice->setBounds(area.removeFromTop(kChoiceBoxHeight));
        break;
    case Kind::Knob:
        label.setBounds(area.removeFromTop(kLabelHeight));
        knob->setBounds(area);
        break;
    }
}
}
