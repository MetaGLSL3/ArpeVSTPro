#pragma once

#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Theory/ProgressionScript.h"

namespace arpe
{
class MetalLookAndFeel;
class PluginProcessor;

class ProgressionEditor final : public juce::Component
{
public:
    static constexpr float kLengthStep = 1.0f;
    static constexpr float kMinimumLength = 1.0f;
    static constexpr float kMaximumLength = 16.0f;

    ProgressionEditor(PluginProcessor& processor, MetalLookAndFeel& theme);

    void refreshFromProcessor();
    bool apply();
    void selectTile(int index);
    void changeSelectedLength(float delta);
    void deleteSelected();
    void transpose(int semitones);
    void setNumeralDisplay(bool numerals);
    void insertChord(const ChordSlot& slot);
    bool importChords(const Progression& imported);
    std::unique_ptr<juce::Component> createFormEditor();
    std::unique_ptr<juce::Component> createChordPalette();

    juce::TextEditor& textField() noexcept { return text; }
    int tileCount() const noexcept { return static_cast<int>(tiles.size()); }
    juce::TextButton& tile(int index) noexcept { return *tiles[static_cast<std::size_t>(index)]; }
    int selectedTile() const noexcept { return selected; }
    juce::String errorText() const { return errorLabel.getText(); }
    const ProgressionSource& source() const noexcept { return script; }
    juce::TextButton& numeralButton() noexcept { return numerals; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void rebuildTiles();
    bool commit(const ProgressionSource& edited);
    void showError(const juce::String& token, int position);
    void clearError();
    void updateEditButtons();
    void showFormEditor();
    void showChordPalette();
    void chooseMidiFile();

    PluginProcessor& audioProcessor;
    MetalLookAndFeel& lookAndFeel;
    juce::TextEditor text;
    juce::TextButton applyButton{"Apply"};
    juce::ComboBox factory;
    juce::Label errorLabel;
    juce::Component tileRow;
    juce::Viewport tileView;
    std::vector<std::unique_ptr<juce::TextButton>> tiles;
    juce::TextButton longer{"+"};
    juce::TextButton shorter{juce::String(juce::CharPointer_UTF8("\xe2\x88\x92"))};
    juce::TextButton remove{"Delete"};
    juce::TextButton transposeDown{juce::String(juce::CharPointer_UTF8("\xe2\x88\x92" "1"))};
    juce::TextButton transposeUp{"+1"};
    juce::TextButton numerals{"I-V"};
    juce::TextButton formButton{"Form"};
    juce::TextButton paletteButton{"Palette"};
    juce::TextButton importButton{"Import"};
    std::unique_ptr<juce::FileChooser> midiChooser;

    ProgressionSource script;
    juce::String shownText;
    int selected = -1;
};
}
