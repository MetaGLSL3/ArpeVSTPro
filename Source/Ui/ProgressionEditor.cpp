#include "Ui/ProgressionEditor.h"

#include <algorithm>

#include "Core/Theory/ChordParser.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateSerializer.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 8;
constexpr int kRowHeight = 30;
constexpr int kErrorHeight = 18;
constexpr int kTileHeight = 36;
constexpr int kTileWidth = 84;
constexpr int kTileGap = 6;
constexpr int kApplyWidth = 80;
constexpr int kFactoryWidth = 260;
constexpr int kEditButtonWidth = 64;
constexpr int kDeleteWidth = 84;
constexpr int kGap = 8;
constexpr int kTileRadioGroup = 1;
constexpr int kFirstFactoryId = 1;
constexpr int kNoSelection = -1;
constexpr int kScrollBarThickness = 6;
constexpr float kErrorFontHeight = 14.0f;
}

ProgressionEditor::ProgressionEditor(PluginProcessor& processor, MetalLookAndFeel& theme)
    : audioProcessor(processor), lookAndFeel(theme)
{
    setTitle("Progression editor");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    ParameterControl::describe(text, "Progression",
                               "Chord symbols separated by spaces, with an optional length in beats such as Gm6:8");
    text.onReturnKey = [this] { apply(); };
    ParameterControl::describe(applyButton, "Apply progression", "Parse and apply the progression text");
    applyButton.onClick = [this] { apply(); };

    for (int index = 0; index < static_cast<int>(kFactoryProgressions.size()); ++index)
        factory.addItem(kFactoryProgressions[static_cast<std::size_t>(index)], kFirstFactoryId + index);
    factory.setTextWhenNothingSelected("Factory progressions");
    ParameterControl::describe(factory, "Factory progressions", "Load one of the factory progressions");
    factory.onChange = [this] {
        if (audioProcessor.loadFactoryProgression(factory.getSelectedId() - kFirstFactoryId))
            refreshFromProcessor();
    };

    errorLabel.setColour(juce::Label::textColourId, theme.textColourOn(PanelTexture::Panel));
    errorLabel.setFont(juce::Font(juce::FontOptions(kErrorFontHeight)));

    ParameterControl::describe(longer, "Lengthen chord", "Add one beat to the selected chord");
    ParameterControl::describe(shorter, "Shorten chord", "Remove one beat from the selected chord");
    ParameterControl::describe(remove, "Delete chord", "Delete the selected chord");
    longer.onClick = [this] { changeSelectedLength(kLengthStep); };
    shorter.onClick = [this] { changeSelectedLength(-kLengthStep); };
    remove.onClick = [this] { deleteSelected(); };

    tileRow.setTitle("Chord tiles");
    tileView.setViewedComponent(&tileRow, false);
    tileView.setScrollBarsShown(false, true);
    tileView.setScrollBarThickness(kScrollBarThickness);

    for (juce::Component* component :
         {static_cast<juce::Component*>(&text), static_cast<juce::Component*>(&applyButton),
          static_cast<juce::Component*>(&factory), static_cast<juce::Component*>(&errorLabel),
          static_cast<juce::Component*>(&tileView), static_cast<juce::Component*>(&longer),
          static_cast<juce::Component*>(&shorter), static_cast<juce::Component*>(&remove)})
        addAndMakeVisible(component);

    refreshFromProcessor();
}

void ProgressionEditor::refreshFromProcessor()
{
    const auto current = audioProcessor.progressionText();
    if (current == shownText)
        return;

    shownText = current;
    text.setText(current, false);
    progression = ChordParser::parseProgression(current.toStdString()).progression;
    selected = std::min(selected, static_cast<int>(progression.slots.size()) - 1);
    clearError();
    rebuildTiles();
}

bool ProgressionEditor::apply()
{
    const auto parsed = ChordParser::parseProgression(text.getText().toStdString());
    if (parsed.error.has_value())
    {
        showError(juce::String(parsed.error->token), static_cast<int>(parsed.error->position));
        return false;
    }

    commit(parsed.progression);
    return true;
}

void ProgressionEditor::commit(const Progression& edited)
{
    audioProcessor.setProgressionText(juce::String(ChordParser::formatProgression(edited)));
    refreshFromProcessor();
    clearError();
}

void ProgressionEditor::showError(const juce::String& token, int position)
{
    errorLabel.setText("Unknown chord: " + token, juce::dontSendNotification);
    text.setColour(juce::TextEditor::outlineColourId, Palette::improvMagenta);
    text.setColour(juce::TextEditor::focusedOutlineColourId, Palette::improvMagenta);
    text.setHighlightedRegion({position, position + token.length()});
    text.repaint();
}

void ProgressionEditor::clearError()
{
    errorLabel.setText({}, juce::dontSendNotification);
    text.removeColour(juce::TextEditor::outlineColourId);
    text.removeColour(juce::TextEditor::focusedOutlineColourId);
    text.repaint();
}

void ProgressionEditor::rebuildTiles()
{
    tiles.clear();
    for (std::size_t index = 0; index < progression.slots.size(); ++index)
    {
        auto tileButton = std::make_unique<juce::TextButton>(
            juce::String(ChordParser::formatChordSlot(progression.slots[index])));
        const int position = static_cast<int>(index);
        ParameterControl::describe(*tileButton, "Chord " + juce::String(position + 1),
                                   "Select chord " + juce::String(position + 1) + " to edit its length");
        tileButton->setClickingTogglesState(true);
        tileButton->setRadioGroupId(kTileRadioGroup);
        tileButton->setToggleState(position == selected, juce::dontSendNotification);
        tileButton->onClick = [this, position] { selectTile(position); };
        tileButton->setBounds(position * (kTileWidth + kTileGap), 0, kTileWidth, kTileHeight);
        tileRow.addAndMakeVisible(*tileButton);
        tiles.push_back(std::move(tileButton));
    }

    tileRow.setSize(std::max(1, tileCount() * (kTileWidth + kTileGap)), kTileHeight);
    updateEditButtons();
}

void ProgressionEditor::selectTile(int index)
{
    selected = index >= 0 && index < tileCount() ? index : kNoSelection;
    for (int position = 0; position < tileCount(); ++position)
        tile(position).setToggleState(position == selected, juce::dontSendNotification);
    updateEditButtons();
}

void ProgressionEditor::updateEditButtons()
{
    const bool hasSelection = selected >= 0 && selected < tileCount();
    longer.setEnabled(hasSelection);
    shorter.setEnabled(hasSelection);
    remove.setEnabled(hasSelection && tileCount() > 1);
}

void ProgressionEditor::changeSelectedLength(float delta)
{
    if (selected < 0 || selected >= tileCount())
        return;

    Progression edited = progression;
    auto& slot = edited.slots[static_cast<std::size_t>(selected)];
    slot.lengthInBeats = std::clamp(slot.lengthInBeats + delta, kMinimumLength, kMaximumLength);
    commit(edited);
}

void ProgressionEditor::deleteSelected()
{
    if (selected < 0 || selected >= tileCount() || tileCount() <= 1)
        return;

    Progression edited{};
    for (std::size_t index = 0; index < progression.slots.size(); ++index)
        if (static_cast<int>(index) != selected)
            edited.slots.push_back(progression.slots[index]);

    selected = std::min(selected, static_cast<int>(edited.slots.size()) - 1);
    commit(edited);
    selectTile(selected);
}

void ProgressionEditor::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel);
}

void ProgressionEditor::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    auto top = area.removeFromTop(kRowHeight);
    factory.setBounds(top.removeFromRight(kFactoryWidth));
    top.removeFromRight(kGap);
    applyButton.setBounds(top.removeFromRight(kApplyWidth));
    top.removeFromRight(kGap);
    text.setBounds(top);

    errorLabel.setBounds(area.removeFromTop(kErrorHeight));

    auto bottom = area.removeFromTop(kTileHeight + kScrollBarThickness);
    remove.setBounds(bottom.removeFromRight(kDeleteWidth).withHeight(kTileHeight));
    bottom.removeFromRight(kGap);
    longer.setBounds(bottom.removeFromRight(kEditButtonWidth).withHeight(kTileHeight));
    bottom.removeFromRight(kGap);
    shorter.setBounds(bottom.removeFromRight(kEditButtonWidth).withHeight(kTileHeight));
    bottom.removeFromRight(kGap);
    tileView.setBounds(bottom);
}
}
