#pragma once

#include <array>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Plugin/SeedHistory.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
class MetalLookAndFeel;
class PluginProcessor;

class RangeKeyboard final : public juce::Component
{
public:
    static constexpr int kLowestKey = 24;
    static constexpr int kHighestKey = 108;
    static constexpr int kPreferredHeight = 40;

    explicit RangeKeyboard(juce::AudioProcessorValueTreeState& state);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;

    int low() const;
    int high() const;
    int noteAt(float x) const noexcept;
    float keyLeft(int note) const noexcept;

private:
    juce::RangedAudioParameter& parameterNearest(int note) const;
    void dragTo(const juce::MouseEvent& event);

    juce::AudioProcessorValueTreeState& parameters;
    juce::RangedAudioParameter* dragged = nullptr;
};

class ImprovPanel final : public juce::Component, private juce::Timer
{
public:
    ImprovPanel(PluginProcessor& processor, MetalLookAndFeel& theme);
    ~ImprovPanel() override;

    static juce::StringArray generalParameters();
    static juce::StringArray characterParameters();
    static juce::StringArray shapeParameters();
    static juce::StringArray rangeParameters();
    static juce::StringArray interactionParameters();
    static juce::StringArray seedParameters();

    void paint(juce::Graphics& g) override;
    void resized() override;
    int contentHeight() const noexcept { return laidOutHeight; }

    juce::Button& newIdeaButton() noexcept { return newIdea; }
    juce::Button& historyButton(int index) noexcept;
    RangeKeyboard& rangeKeyboard() noexcept { return keyboard; }
    void refreshHistory();

private:
    struct Group
    {
        std::unique_ptr<juce::Label> heading;
        std::vector<std::unique_ptr<ParameterControl>> controls;
    };

    void addGroup(const juce::String& title, const juce::StringArray& identifiers);
    int layoutControls(const Group& group, juce::Rectangle<int> area, int y);
    void timerCallback() override;

    PluginProcessor& audioProcessor;
    MetalLookAndFeel& lookAndFeel;
    std::vector<Group> groups;
    RangeKeyboard keyboard;
    juce::TextButton newIdea{"New Idea"};
    std::array<juce::TextButton, SeedHistory::kCapacity> history;
    int shownLow = -1;
    int shownHigh = -1;
    int shownSeed = -1;
    int laidOutHeight = 0;
};

class ImprovTab final : public juce::Component
{
public:
    ImprovTab(PluginProcessor& processor, MetalLookAndFeel& theme);

    void paint(juce::Graphics& g) override;
    void resized() override;

    ImprovPanel& panel() noexcept { return content; }

private:
    MetalLookAndFeel& lookAndFeel;
    ImprovPanel content;
    juce::Viewport viewport;
};
}
