#include "Ui/MixerPanel.h"

#include <algorithm>

#include "Plugin/PluginProcessor.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kSwatchWidth = 6;
constexpr int kNameLength = 64;
constexpr int kNameWidth = 70;
constexpr int kColumnGap = 4;
constexpr int kRowGap = 2;
constexpr int kPadding = 6;
constexpr int kTextBoxWidth = 34;
constexpr int kBrowserGap = 4;
constexpr int kSearchHeight = 26;
constexpr int kListRowHeight = 20;
constexpr float kTitleFontHeight = 12.0f;
constexpr float kNameFontHeight = 14.0f;
constexpr float kSwatchCorner = 2.0f;

struct Column
{
    PartField field;
    const char* title;
    int width;
};

constexpr std::array<Column, 14> kColumns{{
    {PartField::Enabled, "On", 34},
    {PartField::Mute, "Mute", 40},
    {PartField::Solo, "Solo", 40},
    {PartField::Channel, "Channel", 76},
    {PartField::Program, "Program", 160},
    {PartField::Transpose, "Transpose", 76},
    {PartField::Velocity, "Velocity", 84},
    {PartField::Volume, "MIDI Volume", 84},
    {PartField::Pan, "MIDI Pan", 84},
    {PartField::Instrument, "Instrument", 130},
    {PartField::Level, "Level", 84},
    {PartField::PanInternal, "Pan", 84},
    {PartField::Reverb, "Reverb", 84},
    {PartField::Delay, "Delay", 84},
}};

constexpr int kMeterWidth = 84;
constexpr int kMeterHeight = 10;
const char* const kMeterTitle = "Meter";

int totalWidth() noexcept
{
    int width = kPadding * 2 + kSwatchWidth + kColumnGap + kNameWidth;
    for (const Column& column : kColumns)
        width += kColumnGap + column.width;
    return width + kColumnGap + kMeterWidth;
}

juce::String partName(PartId part);

juce::String titleOf(PartField field)
{
    for (const Column& column : kColumns)
        if (column.field == field)
            return column.title;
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

MixerRow::MixerRow(juce::AudioProcessorValueTreeState& state, PartId partId, MetalLookAndFeel& theme)
    : part(partId), lookAndFeel(theme)
{
    auto* processor = dynamic_cast<PluginProcessor*>(&state.processor);
    meter = std::make_unique<LevelMeter>(Palette::parts[indexOf(part)], [processor, partId] {
        return processor != nullptr ? processor->takePartLevel(partId) : 0.0f;
    });
    meter->setComponentID("meter" + partName(part));
    addAndMakeVisible(*meter);
    name.setText(partName(part), juce::dontSendNotification);
    name.setFont(juce::Font(juce::FontOptions(kNameFontHeight, juce::Font::bold)));
    name.setColour(juce::Label::textColourId, Palette::steelLight);
    addAndMakeVisible(name);

    for (const Column& column : kColumns)
    {
        switch (column.field)
        {
        case PartField::Enabled:
        case PartField::Mute:
        case PartField::Solo:
            addToggle(state, column.field, {});
            break;
        case PartField::Channel:
        case PartField::Transpose:
        case PartField::BankMsb:
        case PartField::BankLsb:
            addSlider(state, column.field, juce::Slider::IncDecButtons);
            break;
        case PartField::Program:
        {
            auto picker = std::make_unique<ProgramPicker>(state, ParameterIds::part(part, column.field));
            columns.emplace_back(column.field, picker.get());
            addAndMakeVisible(*picker);
            owned.push_back(std::move(picker));
            break;
        }
        case PartField::Instrument:
            addChoice(state, column.field);
            break;
        case PartField::Velocity:
        case PartField::Volume:
        case PartField::Pan:
        case PartField::Level:
        case PartField::PanInternal:
        case PartField::Reverb:
        case PartField::Delay:
            addSlider(state, column.field, juce::Slider::LinearBar);
            break;
        }
    }
}

MixerRow::~MixerRow()
{
    sliderAttachments.clear();
    buttonAttachments.clear();
    comboAttachments.clear();
}

juce::String MixerRow::tooltipOf(PartField field) const
{
    return "Set the " + titleOf(field) + " of the " + partName(part) + " part";
}

juce::StringArray MixerRow::columnTitles()
{
    juce::StringArray titles;
    for (const Column& column : kColumns)
        titles.add(column.title);
    return titles;
}

juce::Component* MixerRow::controlFor(PartField field) noexcept
{
    for (const auto& [columnField, component] : columns)
        if (columnField == field)
            return component;
    return nullptr;
}

juce::ToggleButton& MixerRow::addToggle(juce::AudioProcessorValueTreeState& state, PartField field,
                                        const juce::String& text)
{
    const auto identifier = ParameterIds::part(part, field);
    auto toggle = std::make_unique<juce::ToggleButton>(text);
    toggle->setComponentID(identifier);
    ParameterControl::describe(*toggle, state.getParameter(identifier)->getName(kNameLength), tooltipOf(field));
    buttonAttachments.push_back(std::make_unique<ButtonAttachment>(state, identifier, *toggle));
    auto& reference = *toggle;
    columns.emplace_back(field, toggle.get());
    addAndMakeVisible(*toggle);
    owned.push_back(std::move(toggle));
    return reference;
}

juce::Slider& MixerRow::addSlider(juce::AudioProcessorValueTreeState& state, PartField field,
                                  juce::Slider::SliderStyle style)
{
    const auto identifier = ParameterIds::part(part, field);
    auto slider = std::make_unique<juce::Slider>(style, juce::Slider::TextBoxLeft);
    slider->setComponentID(identifier);
    if (style == juce::Slider::IncDecButtons)
        slider->setTextBoxStyle(juce::Slider::TextBoxLeft, false, kTextBoxWidth, MixerRow::kHeight);
    ParameterControl::describe(*slider, state.getParameter(identifier)->getName(kNameLength), tooltipOf(field));
    sliderAttachments.push_back(std::make_unique<SliderAttachment>(state, identifier, *slider));
    auto& reference = *slider;
    columns.emplace_back(field, slider.get());
    addAndMakeVisible(*slider);
    owned.push_back(std::move(slider));
    return reference;
}

juce::ComboBox& MixerRow::addChoice(juce::AudioProcessorValueTreeState& state, PartField field)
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
    columns.emplace_back(field, combo.get());
    addAndMakeVisible(*combo);
    owned.push_back(std::move(combo));
    return reference;
}

void MixerRow::paint(juce::Graphics& g)
{
    g.setColour(Palette::parts[indexOf(part)]);
    g.fillRoundedRectangle(getLocalBounds().removeFromLeft(kSwatchWidth).toFloat(), kSwatchCorner);
}

void MixerRow::resized()
{
    auto area = getLocalBounds();
    area.removeFromLeft(kSwatchWidth + kColumnGap);
    name.setBounds(area.removeFromLeft(kNameWidth));
    for (std::size_t index = 0; index < kColumns.size() && index < columns.size(); ++index)
    {
        area.removeFromLeft(kColumnGap);
        columns[index].second->setBounds(area.removeFromLeft(kColumns[index].width));
    }
    area.removeFromLeft(kColumnGap);
    meter->setBounds(area.removeFromLeft(kMeterWidth).withSizeKeepingCentre(kMeterWidth, kMeterHeight));
}

MixerPanel::MixerPanel(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    setTitle("Mixer");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (int index = 0; index < kPartCount; ++index)
    {
        rows[static_cast<std::size_t>(index)] = std::make_unique<MixerRow>(state, static_cast<PartId>(index), theme);
        addAndMakeVisible(*rows[static_cast<std::size_t>(index)]);
    }
    setSize(preferredWidth(), preferredHeight());
}

int MixerPanel::preferredWidth() const noexcept
{
    return totalWidth();
}

int MixerPanel::preferredHeight() const noexcept
{
    return kPadding * 2 + kHeaderHeight + kPartCount * (MixerRow::kHeight + kRowGap);
}

void MixerPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
    g.setColour(lookAndFeel.textColourOn(PanelTexture::Panel));
    g.setFont(juce::Font(juce::FontOptions(kTitleFontHeight, juce::Font::bold)));
    int x = kPadding + kSwatchWidth + kColumnGap + kNameWidth;
    for (const Column& column : kColumns)
    {
        x += kColumnGap;
        g.drawText(column.title, x, kPadding, column.width, kHeaderHeight, juce::Justification::centredLeft);
        x += column.width;
    }
    g.drawText(kMeterTitle, x + kColumnGap, kPadding, kMeterWidth, kHeaderHeight, juce::Justification::centredLeft);
}

void MixerPanel::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    area.removeFromTop(kHeaderHeight);
    for (auto& row : rows)
    {
        row->setBounds(area.removeFromTop(MixerRow::kHeight));
        area.removeFromTop(kRowGap);
    }
}

MixerTab::MixerTab(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme)
    : lookAndFeel(theme), content(state, theme)
{
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(false, true);
    addAndMakeVisible(viewport);
}

void MixerTab::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

void MixerTab::resized()
{
    const int contentHeight = content.preferredHeight();
    const int viewportHeight = std::min(getHeight(), contentHeight + viewport.getScrollBarThickness());
    viewport.setBounds(getLocalBounds().withHeight(viewportHeight));
    content.setSize(std::max(content.preferredWidth(), viewport.getMaximumVisibleWidth()), contentHeight);
}
}
