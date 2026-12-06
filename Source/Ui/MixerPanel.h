#pragma once

#include <array>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Parts/PartId.h"
#include "Plugin/Parameters.h"
#include "Ui/PartLegend.h"

namespace arpe
{
class MetalLookAndFeel;

class ProgramPicker final : public juce::TextButton
{
public:
    ProgramPicker(juce::AudioProcessorValueTreeState& state, const juce::String& parameterId);

    static std::vector<int> matches(const juce::StringArray& names, const juce::String& query);

    void choose(int index);
    juce::StringArray names() const;

private:
    void clicked() override;

    juce::AudioParameterChoice& parameter;
    juce::ParameterAttachment attachment;
};

class ProgramBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    static constexpr int kWidth = 260;
    static constexpr int kHeight = 320;

    ProgramBrowser(ProgramPicker& picker, juce::StringArray programNames);

    void resized() override;
    void setQuery(const juce::String& query);
    int visibleCount() const noexcept { return static_cast<int>(visible.size()); }

private:
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& event) override;
    void returnKeyPressed(int row) override;

    ProgramPicker& owner;
    juce::StringArray names;
    std::vector<int> visible;
    juce::TextEditor search;
    juce::ListBox list;
};

class MixerStrip final : public juce::Component
{
public:
    static constexpr int kPreferredWidth = 144;
    static constexpr int kPreferredHeight = 492;

    MixerStrip(juce::AudioProcessorValueTreeState& state, PartId part, MetalLookAndFeel& theme);
    ~MixerStrip() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    juce::Component* controlFor(PartField field) noexcept;
    LevelMeter& levelMeter() noexcept { return *meter; }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    juce::String tooltipOf(PartField field) const;
    juce::ToggleButton& addToggle(juce::AudioProcessorValueTreeState& state, PartField field,
                                  const juce::String& text);
    void addCaption(PartField field, const juce::String& text);
    juce::Label* captionFor(PartField field) noexcept;
    void layoutField(PartField field, juce::Rectangle<int> bounds);
    juce::Slider& addSlider(juce::AudioProcessorValueTreeState& state, PartField field,
                            juce::Slider::SliderStyle style);
    juce::ComboBox& addChoice(juce::AudioProcessorValueTreeState& state, PartField field);

    PartId part;
    MetalLookAndFeel& lookAndFeel;
    juce::Label name;
    std::unique_ptr<LevelMeter> meter;
    std::vector<std::pair<PartField, juce::Component*>> controls;
    std::vector<std::pair<PartField, juce::Label*>> captions;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::unique_ptr<juce::Label>> ownedCaptions;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
};

class MixerPanel final : public juce::Component
{
public:
    static constexpr int kHeaderHeight = 22;

    MixerPanel(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme);

    void paint(juce::Graphics& g) override;
    void resized() override;

    MixerStrip& strip(PartId part) noexcept { return *strips[indexOf(part)]; }
    int preferredWidth() const noexcept;
    int preferredHeight() const noexcept;

private:
    MetalLookAndFeel& lookAndFeel;
    std::array<std::unique_ptr<MixerStrip>, kPartCount> strips;
};

class MixerTab final : public juce::Component
{
public:
    MixerTab(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme);

    void paint(juce::Graphics& g) override;
    void resized() override;

    MixerPanel& panel() noexcept { return content; }

private:
    MetalLookAndFeel& lookAndFeel;
    MixerPanel content;
    juce::Viewport viewport;
};
}
