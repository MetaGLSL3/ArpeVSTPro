#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Plugin/ParameterCache.h"
#include "Ui/ChordStrip.h"
#include "Ui/ControlPanel.h"
#include "Ui/HeaderBar.h"
#include "Ui/KeyboardRuler.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/PartLegend.h"
#include "Ui/ProgressionEditor.h"
#include "Ui/VoicePathPanel.h"
#include "Visual/VisualCanvas.h"

namespace arpe
{
class PluginProcessor;

class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int kDefaultWidth = 1280;
    static constexpr int kDefaultHeight = 800;
    static constexpr double kAspectRatio = 1.6;
    static constexpr float kMinimumScale = 0.75f;
    static constexpr float kMaximumScale = 2.0f;
    static constexpr int kRefreshHz = 30;

    static const juce::Rectangle<int> headerArea;
    static const juce::Rectangle<int> controlArea;
    static const juce::Rectangle<int> chordStripArea;
    static const juce::Rectangle<int> legendArea;
    static const juce::Rectangle<int> rulerArea;
    static const juce::Rectangle<int> canvasArea;
    static const juce::Rectangle<int> voicePathArea;
    static const juce::Rectangle<int> progressionArea;

    explicit PluginEditor(PluginProcessor& processor);
    ~PluginEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    float scale() const noexcept;
    void refresh();
    void showAbout();
    void showPresetBrowser();
    void showInspire();
    void showMidiLearnMenu(const juce::String& parameterId);

    HeaderBar& headerBar() noexcept { return header; }
    ControlPanel& controlPanel() noexcept { return controls; }
    ChordStrip& chordStrip() noexcept { return chords; }
    PartLegend& partLegend() noexcept { return legend; }
    KeyboardRuler& keyboardRuler() noexcept { return ruler; }
    VoicePathPanel& voicePathPanel() noexcept { return voicePaths; }
    ProgressionEditor& progressionEditor() noexcept { return progression; }
    VisualCanvas& visualCanvas() noexcept { return canvas; }
    juce::Component& content() noexcept { return layout; }

private:
    class Layout final : public juce::Component
    {
    public:
        void paint(juce::Graphics& g) override;
    };

    class LearnClicks final : public juce::MouseListener
    {
    public:
        explicit LearnClicks(PluginEditor& editor) : owner(editor) {}
        void mouseDown(const juce::MouseEvent& event) override;

    private:
        PluginEditor& owner;
    };

    void timerCallback() override;

    PluginProcessor& audioProcessor;
    MetalLookAndFeel theme;
    ParameterCache cache;
    juce::TooltipWindow tooltips{this};
    Layout layout;
    HeaderBar header;
    ControlPanel controls;
    ChordStrip chords;
    PartLegend legend{theme};
    KeyboardRuler ruler;
    VoicePathPanel voicePaths;
    ProgressionEditor progression;
    VisualCanvas canvas;
    ChordVoiceSnapshot latest{};
    juce::Component::SafePointer<juce::DialogWindow> aboutWindow;
    LearnClicks learnClicks{*this};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
}
