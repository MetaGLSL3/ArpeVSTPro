#pragma once

#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
class PluginProcessor;

class IconButton final : public juce::Button
{
public:
    IconButton(const juce::String& name, MetalLookAndFeel& theme, Icon offIcon, Icon onIcon);

    void paintButton(juce::Graphics& g, bool isHighlighted, bool isDown) override;

private:
    MetalLookAndFeel& lookAndFeel;
    Icon iconWhenOff;
    Icon iconWhenOn;
};

class PresetComboBox final : public juce::ComboBox
{
public:
    std::function<void()> onPopup;

    void showPopup() override;
};

class MidiDragSource final : public juce::TextButton
{
public:
    explicit MidiDragSource(const juce::String& text) : juce::TextButton(text) {}

    std::function<juce::File()> makeFile;

    void mouseDrag(const juce::MouseEvent& event) override;

private:
    bool dragging = false;
};

class HeaderBar final : public juce::Component
{
public:
    HeaderBar(PluginProcessor& processor, MetalLookAndFeel& theme);
    ~HeaderBar() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void refreshPresets();
    void refreshWorkflow();
    std::function<void()> onAbout;
    std::function<void()> onBrowse;
    std::function<void()> onInspire;

private:
    void loadSelectedPreset();
    void exportMidi();
    void exportCapture();
    juce::File exportToTemporaryFile();
    juce::File captureToTemporaryFile();

    PluginProcessor& audioProcessor;
    MetalLookAndFeel& lookAndFeel;
    IconButton play;
    ParameterControl hostSync;
    juce::Label tempoLabel;
    juce::Slider tempo;
    PresetComboBox presets;
    juce::TextButton previousPreset{"<"};
    juce::TextButton nextPreset{">"};
    juce::TextButton browse{"Browse"};
    juce::TextButton undoButton{"Undo"};
    juce::TextButton redoButton{"Redo"};
    juce::TextButton compare{"A"};
    juce::TextButton copyCompare{"A>B"};
    juce::TextButton inspireButton{"Inspire"};
    juce::TextButton save{"Save"};
    juce::TextButton load{"Load"};
    juce::TextButton panic{"Panic"};
    juce::TextButton exportButton{"Export"};
    MidiDragSource dragHandle{"Drag"};
    MidiDragSource captureButton{"Capture"};
    std::unique_ptr<juce::FileChooser> midiChooser;
    IconButton about;
    juce::Array<juce::File> presetFiles;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> playAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tempoAttachment;
};
}
