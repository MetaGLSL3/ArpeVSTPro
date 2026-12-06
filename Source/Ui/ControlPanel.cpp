#include "Ui/ControlPanel.h"

#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/ImprovPanel.h"
#include "Ui/SongTab.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/MixerPanel.h"
#include "Ui/StandalonePanel.h"

namespace arpe
{
namespace
{
constexpr int kSectionPadding = 10;
constexpr int kKnobColumns = 3;
constexpr int kTabBarDepth = 30;
constexpr int kPanelInset = 6;
}

ParameterSection::ParameterSection(juce::AudioProcessorValueTreeState& state, const juce::StringArray& parameterIds,
                                   MetalLookAndFeel& theme)
    : lookAndFeel(theme)
{
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (const auto& identifier : parameterIds)
    {
        controls.push_back(
            std::make_unique<ParameterControl>(state, identifier, theme.textColourOn(PanelTexture::Panel)));
        addAndMakeVisible(*controls.back());
    }
}

void ParameterSection::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

void ParameterSection::resized()
{
    const auto area = getLocalBounds().reduced(kSectionPadding);
    const int columnWidth = area.getWidth() / kKnobColumns;
    int y = area.getY();
    int column = 0;

    for (const auto& control : controls)
    {
        if (control->kind() == ParameterControl::Kind::Knob)
        {
            control->setBounds(area.getX() + column * columnWidth, y, columnWidth, control->preferredHeight());
            if (++column == kKnobColumns)
            {
                column = 0;
                y += control->preferredHeight();
            }
            continue;
        }

        if (column != 0)
        {
            column = 0;
            y += ParameterControl::kKnobHeight;
        }
        control->setBounds(area.getX(), y, area.getWidth(), control->preferredHeight());
        y += control->preferredHeight();
    }
}

juce::StringArray ControlPanel::harmonyParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::voicesOn, Ids::chordSource, Ids::liveQuantize, Ids::leadingMode, Ids::pathRate,
            Ids::voiceCount, Ids::lowNote,   Ids::highNote,     Ids::temperature, Ids::pathSpan};
}

juce::StringArray ControlPanel::arpParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::arpOn,      Ids::arpMode, Ids::arpRate,    Ids::arpVelocity,
            Ids::arpOctaves, Ids::arpGate, Ids::arpRatchet, Ids::swing};
}

juce::StringArray ControlPanel::outputParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::synthOn,    Ids::routing,     Ids::outputPart, Ids::synthTone,    Ids::volume,
            Ids::reverbSize, Ids::reverbLevel, Ids::delayTime,  Ids::delayFeedback};
}

ControlPanel::ControlPanel(PluginProcessor& processor, MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    auto& state = processor.parameters();
    setTitle("Controls");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    tabs.setTabBarDepth(kTabBarDepth);
    tabs.setOutline(0);

    const auto tabColour = Palette::steelMid;
    tabs.addTab("Harmony", tabColour, new ParameterSection(state, harmonyParameters(), theme), true);
    tabs.addTab("Arp", tabColour, new ParameterSection(state, arpParameters(), theme), true);
    tabs.addTab("Improv", tabColour, new ImprovTab(processor, theme), true);
    tabs.addTab("Song", tabColour, new SongTab(processor, theme), true);
    tabs.addTab("Mixer", tabColour, new MixerTab(state, theme), true);
    tabs.addTab("Output", tabColour, new ParameterSection(state, outputParameters(), theme), true);
    if (processor.hostedInstruments() != nullptr)
        tabs.addTab("Standalone", tabColour, new StandalonePanel(processor, theme), true);
    for (int index = 0; index < tabs.getNumTabs(); ++index)
    {
        const auto name = tabs.getTabNames()[index];
        ParameterControl::describe(*tabs.getTabbedButtonBar().getTabButton(index), name + " tab",
                                   "Show the " + name + " controls");
    }
    addAndMakeVisible(tabs);
}

void ControlPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark);
}

void ControlPanel::resized()
{
    tabs.setBounds(getLocalBounds().reduced(kPanelInset));
}
}
