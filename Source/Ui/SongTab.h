#pragma once

#include <array>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Core/Song/SectionProfile.h"
#include "Core/Song/SongPlan.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
class RootNoteSelector final : public juce::Component
{
public:
    RootNoteSelector(PluginProcessor& processor, MetalLookAndFeel& theme);
    void paint(juce::Graphics& g) override;
    void resized() override;
    juce::TextButton& button(int index) noexcept;

private:
    PluginProcessor& processor;
    MetalLookAndFeel& lookAndFeel;
    std::array<juce::TextButton, kPitchClasses> buttons;
};

struct TimelineBlock
{
    SectionType type = SectionType::Verse;
    int sectionIndex = 0;
    int barStart = 0;
    int bars = 0;
    int x = 0;
    int width = 0;
    juce::String label;
};

class SongTimeline final : public juce::Component, private juce::Timer
{
public:
    SongTimeline(PluginProcessor& processor, MetalLookAndFeel& theme);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;

    static std::vector<TimelineBlock> blocksOf(const SongPlan& plan);
    static std::vector<TimelineBlock> blocksOf(const SongPlan& plan, int width);
    static void editToCustom(juce::AudioProcessorValueTreeState& state);

private:
    void timerCallback() override;
    void showMenu(int block);

    PluginProcessor& processor;
    MetalLookAndFeel& lookAndFeel;
    std::vector<TimelineBlock> blocks;
    ChordVoiceSnapshot snapshot{};
};

class SectionMatrixControl final : public juce::Component
{
public:
    SectionMatrixControl(PluginProcessor& processor, MetalLookAndFeel& theme);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void reset();

private:
    PluginProcessor& processor;
    MetalLookAndFeel& lookAndFeel;
    SectionMatrix matrix;
    std::array<juce::ToggleButton, kSectionTypeCount * kPartCount> cells;
    juce::TextButton resetButton{"Reset"};
};

class SongPanel final : public juce::Component, private juce::Timer
{
public:
    SongPanel(PluginProcessor& processor, MetalLookAndFeel& theme);
    ~SongPanel() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    int contentHeight() const noexcept;

    static juce::StringArray layoutParameters();
    static juce::StringArray lengthParameters();
    static juce::StringArray partsParameters();
    static juce::StringArray seedParameters();
    static juce::StringArray drumParameters();

private:
    void timerCallback() override;
    void refreshWarnings();
    void addControls(const juce::String& heading, const juce::StringArray& identifiers, int& y);

    PluginProcessor& processor;
    MetalLookAndFeel& lookAndFeel;
    RootNoteSelector roots;
    SongTimeline timeline;
    SectionMatrixControl sectionMatrix;
    std::vector<std::unique_ptr<ParameterControl>> controls;
    juce::TextButton newSong{"New Song"};
    juce::TextButton newChords{"New Chords"};
    juce::TextButton newGroove{"New Groove"};
    juce::TextEditor seedEditor;
    juce::ToggleButton seedLock{"Lock"};
    juce::Label planLabel;
    juce::Label warningLabel;
    juce::Label liveWarning;
    int laidOutHeight = 0;
};

class SongTab final : public juce::Component
{
public:
    SongTab(PluginProcessor& processor, MetalLookAndFeel& theme);
    void paint(juce::Graphics& g) override;
    void resized() override;
    SongPanel& panel() noexcept;

private:
    MetalLookAndFeel& lookAndFeel;
    SongPanel content;
    juce::Viewport viewport;
};
}
