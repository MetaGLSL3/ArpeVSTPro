#include "Ui/MixerPanel.h"

#include <algorithm>

#include "Plugin/PluginProcessor.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kNameLength = 64;
constexpr int kPadding = 6;
constexpr int kBrowserGap = 4;
constexpr int kSearchHeight = 26;
constexpr int kListRowHeight = 20;
constexpr float kTitleFontHeight = 12.0f;
constexpr float kNameFontHeight = 14.0f;
constexpr float kCaptionFontHeight = 9.0f;
constexpr float kStripCorner = 4.0f;
constexpr int kStripPadding = 7;
constexpr int kStripGap = 4;
constexpr int kStripHeaderHeight = 26;
constexpr int kToggleHeight = 22;
constexpr int kCaptionHeight = 10;
constexpr int kControlHeight = 20;
constexpr int kLabeledControlHeight = 32;
constexpr int kLevelSectionHeight = 98;
constexpr int kLevelSliderWidth = 52;
constexpr int kMeterWidth = 12;
constexpr int kTextBoxWidth = 36;
constexpr int kTextBoxHeight = 18;
constexpr int kPanelHeaderGap = 4;
constexpr int kStripSeparatorGap = 8;

struct MixerControl
{
    PartField field;
    const char* title;
};

constexpr std::array<MixerControl, 14> kControls{{
    {PartField::Enabled, "On"},
    {PartField::Mute, "Mute"},
    {PartField::Solo, "Solo"},
    {PartField::Channel, "Channel"},
    {PartField::Program, "Program"},
    {PartField::Transpose, "Transpose"},
    {PartField::Velocity, "Velocity"},
    {PartField::Volume, "MIDI Volume"},
    {PartField::Pan, "MIDI Pan"},
    {PartField::Instrument, "Instrument"},
    {PartField::Level, "Level"},
    {PartField::PanInternal, "Pan"},
    {PartField::Reverb, "Reverb"},
    {PartField::Delay, "Delay"},
}};

juce::String partName(PartId part);
juce::String controlTitle(PartField field);

juce::String titleOf(PartField field)
{
    return controlTitle(field);
}

juce::String controlTitle(PartField field)
{
    for (const MixerControl& control : kControls)
        if (control.field == field)
            return control.title;
    return {};
}

juce::String partName(PartId part)
{
    const std::array<const char*, kPartCount> names{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
    return names[indexOf(part)];
}
}

ProgramPicker::ProgramPicker(juce::AudioProcessorValueTreeState& state, const juce::String& parameterId)
    : parameter(*dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(parameterId))),
      attachment(parameter, [this](float value) { setButtonText(parameter.choices[juce::roundToInt(value)]); })
{
    setComponentID(parameterId);
    ParameterControl::describe(*this, parameter.getName(kNameLength), "Search and choose a General MIDI program");
    attachment.sendInitialUpdate();
}

std::vector<int> ProgramPicker::matches(const juce::StringArray& names, const juce::String& query)
{
    std::vector<int> result;
    const auto trimmed = query.trim();
    for (int index = 0; index < names.size(); ++index)
        if (trimmed.isEmpty() || names[index].containsIgnoreCase(trimmed) ||
            juce::String(index) == trimmed)
            result.push_back(index);
    return result;
}

void ProgramPicker::choose(int index)
{
    attachment.setValueAsCompleteGesture(static_cast<float>(juce::jlimit(0, parameter.choices.size() - 1, index)));
}

juce::StringArray ProgramPicker::names() const
{
    return parameter.choices;
}

void ProgramPicker::clicked()
{
    auto browser = std::make_unique<ProgramBrowser>(*this, parameter.choices);
    browser->setSize(ProgramBrowser::kWidth, ProgramBrowser::kHeight);
    juce::CallOutBox::launchAsynchronously(std::move(browser), getScreenBounds(), nullptr);
}

ProgramBrowser::ProgramBrowser(ProgramPicker& picker, juce::StringArray programNames)
    : owner(picker), names(std::move(programNames))
{
    search.setTextToShowWhenEmpty("Search", juce::Colours::grey);
    search.setTitle("Program search");
    search.onTextChange = [this] { setQuery(search.getText()); };
    list.setModel(this);
    list.setRowHeight(kListRowHeight);
    list.setTitle("Programs");
    addAndMakeVisible(search);
    addAndMakeVisible(list);
    setQuery({});
}

void ProgramBrowser::resized()
{
    auto area = getLocalBounds().reduced(kBrowserGap);
    search.setBounds(area.removeFromTop(kSearchHeight));
    area.removeFromTop(kBrowserGap);
    list.setBounds(area);
}

void ProgramBrowser::setQuery(const juce::String& query)
{
    visible = ProgramPicker::matches(names, query);
    list.updateContent();
    list.repaint();
}

int ProgramBrowser::getNumRows()
{
    return static_cast<int>(visible.size());
}

void ProgramBrowser::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= getNumRows())
        return;
    if (selected)
        g.fillAll(Palette::steelMid);
    g.setColour(selected ? Palette::ink : Palette::steelLight);
    g.drawText(names[visible[static_cast<std::size_t>(row)]], kBrowserGap, 0, width - kBrowserGap, height,
               juce::Justification::centredLeft);
}

void ProgramBrowser::listBoxItemClicked(int row, const juce::MouseEvent&)
{
    returnKeyPressed(row);
}

void ProgramBrowser::returnKeyPressed(int row)
{
    if (row < 0 || row >= getNumRows())
        return;
    owner.choose(visible[static_cast<std::size_t>(row)]);
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
}

MixerStrip::MixerStrip(juce::AudioProcessorValueTreeState& state, PartId partId, MetalLookAndFeel& theme)
    : part(partId), lookAndFeel(theme)
{
    auto* processor = dynamic_cast<PluginProcessor*>(&state.processor);
    meter = std::make_unique<LevelMeter>(Palette::parts[indexOf(part)], [processor, partId] {
        return processor != nullptr ? processor->takePartLevel(partId) : 0.0f;
    });
    meter->setComponentID("meter" + partName(part));
    meter->setTitle(partName(part) + " level meter");
    addAndMakeVisible(*meter);
    name.setText(partName(part), juce::dontSendNotification);
    name.setFont(juce::Font(juce::FontOptions(kNameFontHeight, juce::Font::bold)));
    name.setColour(juce::Label::textColourId, Palette::ink);
    name.setJustificationType(juce::Justification::centred);
    name.setTitle(partName(part));
    addAndMakeVisible(name);

    for (const MixerControl& control : kControls)
    {
        switch (control.field)
        {
        case PartField::Enabled:
        case PartField::Mute:
        case PartField::Solo:
            addToggle(state, control.field, control.title);
            break;
        case PartField::Channel:
        case PartField::Transpose:
        case PartField::BankMsb:
        case PartField::BankLsb:
            addCaption(control.field, control.title);
            addSlider(state, control.field, juce::Slider::IncDecButtons);
            break;
        case PartField::Program:
        {
            addCaption(control.field, control.title);
            auto picker = std::make_unique<ProgramPicker>(state, ParameterIds::part(part, control.field));
            controls.emplace_back(control.field, picker.get());
            addAndMakeVisible(*picker);
            owned.push_back(std::move(picker));
            break;
        }
        case PartField::Instrument:
            addCaption(control.field, control.title);
            addChoice(state, control.field);
            break;
        case PartField::Velocity:
        case PartField::Volume:
        case PartField::Pan:
        case PartField::Level:
        case PartField::PanInternal:
        case PartField::Reverb:
        case PartField::Delay:
            addCaption(control.field, control.title);
            addSlider(state, control.field, control.field == PartField::Level ? juce::Slider::LinearVertical
                                                                               : juce::Slider::LinearBar);
            break;
        }
    }
}

MixerStrip::~MixerStrip()
{
    sliderAttachments.clear();
    buttonAttachments.clear();
    comboAttachments.clear();
}

juce::String MixerStrip::tooltipOf(PartField field) const
{
    return "Set the " + titleOf(field) + " of the " + partName(part) + " part";
}

juce::Component* MixerStrip::controlFor(PartField field) noexcept
{
    for (const auto& [controlField, component] : controls)
        if (controlField == field)
            return component;
    return nullptr;
}

juce::Label* MixerStrip::captionFor(PartField field) noexcept
{
    for (const auto& [captionField, caption] : captions)
        if (captionField == field)
            return caption;
    return nullptr;
}

void MixerStrip::addCaption(PartField field, const juce::String& text)
{
    auto label = std::make_unique<juce::Label>();
    label->setText(text.toUpperCase(), juce::dontSendNotification);
    label->setFont(juce::Font(juce::FontOptions(kCaptionFontHeight, juce::Font::bold)));
    label->setColour(juce::Label::textColourId, Palette::steelMid);
    label->setJustificationType(juce::Justification::centredLeft);
    label->setTitle(text);
    captions.emplace_back(field, label.get());
    addAndMakeVisible(*label);
    ownedCaptions.push_back(std::move(label));
}

juce::ToggleButton& MixerStrip::addToggle(juce::AudioProcessorValueTreeState& state, PartField field,
                                          const juce::String& text)
{
    const auto identifier = ParameterIds::part(part, field);
    auto toggle = std::make_unique<juce::ToggleButton>(text);
    toggle->setComponentID(identifier);
    ParameterControl::describe(*toggle, state.getParameter(identifier)->getName(kNameLength), tooltipOf(field));
    buttonAttachments.push_back(std::make_unique<ButtonAttachment>(state, identifier, *toggle));
    auto& reference = *toggle;
    controls.emplace_back(field, toggle.get());
    addAndMakeVisible(*toggle);
    owned.push_back(std::move(toggle));
    return reference;
}

juce::Slider& MixerStrip::addSlider(juce::AudioProcessorValueTreeState& state, PartField field,
                                    juce::Slider::SliderStyle style)
{
    const auto identifier = ParameterIds::part(part, field);
    const auto textBoxPosition = style == juce::Slider::LinearVertical ? juce::Slider::TextBoxBelow
                                                                        : juce::Slider::TextBoxLeft;
    auto slider = std::make_unique<juce::Slider>(style, textBoxPosition);
    slider->setComponentID(identifier);
    if (style == juce::Slider::IncDecButtons)
        slider->setTextBoxStyle(juce::Slider::TextBoxLeft, false, kTextBoxWidth, kControlHeight);
    else if (style == juce::Slider::LinearVertical)
        slider->setTextBoxStyle(juce::Slider::TextBoxBelow, false, kLevelSliderWidth, kTextBoxHeight);
    else
        slider->setTextBoxStyle(juce::Slider::TextBoxLeft, false, kTextBoxWidth, kTextBoxHeight);
    ParameterControl::describe(*slider, state.getParameter(identifier)->getName(kNameLength), tooltipOf(field));
    sliderAttachments.push_back(std::make_unique<SliderAttachment>(state, identifier, *slider));
    auto& reference = *slider;
    controls.emplace_back(field, slider.get());
    addAndMakeVisible(*slider);
    owned.push_back(std::move(slider));
    return reference;
}

juce::ComboBox& MixerStrip::addChoice(juce::AudioProcessorValueTreeState& state, PartField field)
{
    const auto identifier = ParameterIds::part(part, field);
    auto* parameter = dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(identifier));
    auto combo = std::make_unique<juce::ComboBox>();
    combo->setComponentID(identifier);
    if (parameter != nullptr)
        combo->addItemList(parameter->choices, 1);
    ParameterControl::describe(*combo, state.getParameter(identifier)->getName(kNameLength), tooltipOf(field));
    comboAttachments.push_back(std::make_unique<ComboAttachment>(state, identifier, *combo));
    auto& reference = *combo;
    controls.emplace_back(field, combo.get());
    addAndMakeVisible(*combo);
    owned.push_back(std::move(combo));
    return reference;
}

void MixerStrip::layoutField(PartField field, juce::Rectangle<int> bounds)
{
    if (auto* caption = captionFor(field))
        caption->setBounds(bounds.removeFromTop(kCaptionHeight));
    bounds.removeFromTop(2);
    if (auto* control = controlFor(field))
        control->setBounds(bounds);
}

void MixerStrip::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);
    g.setColour(Palette::steelMid.withAlpha(0.45f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), kStripCorner, 1.0f);
    auto header = bounds.reduced(static_cast<float>(kStripPadding))
                      .removeFromTop(static_cast<float>(kStripHeaderHeight));
    g.setColour(Palette::parts[indexOf(part)]);
    g.fillRoundedRectangle(header, kStripCorner);
}

void MixerStrip::resized()
{
    auto area = getLocalBounds().reduced(kStripPadding);
    name.setBounds(area.removeFromTop(kStripHeaderHeight));
    area.removeFromTop(kStripGap);

    auto toggleArea = area.removeFromTop(kToggleHeight);
    constexpr int kToggleGap = 2;
    const int toggleWidth = (toggleArea.getWidth() - 2 * kToggleGap) / 3;
    int toggleX = toggleArea.getX();
    for (const PartField field : {PartField::Enabled, PartField::Mute, PartField::Solo})
    {
        if (auto* toggle = controlFor(field))
            toggle->setBounds(toggleX, toggleArea.getY(), toggleWidth, toggleArea.getHeight());
        toggleX += toggleWidth + kToggleGap;
    }

    area.removeFromTop(kStripGap);
    layoutField(PartField::Program, area.removeFromTop(kLabeledControlHeight));
    area.removeFromTop(kStripGap);
    layoutField(PartField::Instrument, area.removeFromTop(kLabeledControlHeight));
    area.removeFromTop(kStripGap);

    auto routingArea = area.removeFromTop(kLabeledControlHeight);
    const int routingWidth = (routingArea.getWidth() - kStripGap) / 2;
    layoutField(PartField::Channel, routingArea.removeFromLeft(routingWidth));
    routingArea.removeFromLeft(kStripGap);
    layoutField(PartField::Transpose, routingArea);
    area.removeFromTop(kStripGap);
    layoutField(PartField::Velocity, area.removeFromTop(kLabeledControlHeight));
    area.removeFromTop(kStripGap);

    auto levelArea = area.removeFromTop(kLevelSectionHeight);
    if (auto* caption = captionFor(PartField::Level))
        caption->setBounds(levelArea.removeFromTop(kCaptionHeight));
    levelArea.removeFromTop(2);
    auto meterArea = levelArea.reduced(0, 3);
    const int levelGroupWidth = kLevelSliderWidth + kStripGap + kMeterWidth;
    const int levelX = meterArea.getCentreX() - levelGroupWidth / 2;
    if (auto* levelSlider = controlFor(PartField::Level))
        levelSlider->setBounds(levelX, meterArea.getY(), kLevelSliderWidth, meterArea.getHeight());
    meter->setBounds(levelX + kLevelSliderWidth + kStripGap, meterArea.getY(), kMeterWidth, meterArea.getHeight());
    area.removeFromTop(kStripGap);

    constexpr std::array<PartField, 5> kSendFields{
        PartField::Volume, PartField::Pan, PartField::PanInternal, PartField::Reverb, PartField::Delay};
    for (std::size_t index = 0; index < kSendFields.size(); ++index)
    {
        layoutField(kSendFields[index], area.removeFromTop(kLabeledControlHeight));
        if (index + 1 < kSendFields.size())
            area.removeFromTop(kStripGap);
    }
}

MixerPanel::MixerPanel(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    setTitle("Mixer");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (int index = 0; index < kPartCount; ++index)
    {
        strips[static_cast<std::size_t>(index)] =
            std::make_unique<MixerStrip>(state, static_cast<PartId>(index), theme);
        addAndMakeVisible(*strips[static_cast<std::size_t>(index)]);
    }
    setSize(preferredWidth(), preferredHeight());
}

int MixerPanel::preferredWidth() const noexcept
{
    return kPadding * 2 + kPartCount * MixerStrip::kPreferredWidth + (kPartCount - 1) * kStripSeparatorGap;
}

int MixerPanel::preferredHeight() const noexcept
{
    return kPadding * 2 + kHeaderHeight + kPanelHeaderGap + MixerStrip::kPreferredHeight;
}

void MixerPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
    g.setColour(lookAndFeel.textColourOn(PanelTexture::Panel));
    g.setFont(juce::Font(juce::FontOptions(kTitleFontHeight, juce::Font::bold)));
    g.drawText("MIXER", kPadding, kPadding, 100, kHeaderHeight, juce::Justification::centredLeft);
    g.setColour(Palette::steelMid);
    g.setFont(juce::Font(juce::FontOptions(kCaptionFontHeight, juce::Font::bold)));
    g.drawText("6 VERTICAL CHANNEL STRIPS", kPadding, kPadding, getWidth() - 2 * kPadding, kHeaderHeight,
               juce::Justification::centredRight);
}

void MixerPanel::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    area.removeFromTop(kHeaderHeight + kPanelHeaderGap);
    for (auto& strip : strips)
    {
        strip->setBounds(area.removeFromLeft(MixerStrip::kPreferredWidth).withHeight(MixerStrip::kPreferredHeight));
        area.removeFromLeft(kStripSeparatorGap);
    }
}

MixerTab::MixerTab(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme)
    : lookAndFeel(theme), content(state, theme)
{
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, true);
    addAndMakeVisible(viewport);
}

void MixerTab::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

void MixerTab::resized()
{
    viewport.setBounds(getLocalBounds());
    content.setSize(std::max(content.preferredWidth(), viewport.getMaximumVisibleWidth()),
                    std::max(content.preferredHeight(), viewport.getMaximumVisibleHeight()));
}
}
