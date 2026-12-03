#pragma once

#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Theory/Chord.h"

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

    juce::TextEditor& textField() noexcept { return text; }
    int tileCount() const noexcept { return static_cast<int>(tiles.size()); }
    juce::TextButton& tile(int index) noexcept { return *tiles[static_cast<std::size_t>(index)]; }
    int selectedTile() const noexcept { return selected; }
    juce::String errorText() const { return errorLabel.getText(); }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void rebuildTiles();
    void commit(const Progression& edited);
    void showError(const juce::String& token, int position);
    void clearError();
    void updateEditButtons();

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

    Progression progression{};
    juce::String shownText;
    int selected = -1;
};
}
