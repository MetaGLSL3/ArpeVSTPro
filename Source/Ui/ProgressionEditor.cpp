#include "Ui/ProgressionEditor.h"

#include <algorithm>
#include <optional>

#include "Core/Theory/ChordParser.h"
#include "Plugin/Midi/MidiChordImport.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateSerializer.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"
#include "Ui/ProgressionTools.h"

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
constexpr int kApplyWidth = 72;
constexpr int kFactoryWidth = 200;
constexpr int kEditButtonWidth = 64;
constexpr int kDeleteWidth = 84;
constexpr int kTransposeWidth = 40;
constexpr int kNumeralWidth = 48;
constexpr int kFormWidth = 56;
constexpr int kToolWidth = 64;
constexpr int kGap = 8;
constexpr int kTileRadioGroup = 1;
constexpr int kFirstFactoryId = 1;
constexpr int kNoSelection = -1;
constexpr int kScrollBarThickness = 6;
constexpr int kSemitone = 1;
constexpr float kErrorFontHeight = 14.0f;
const juce::String kMidiPattern{"*.mid;*.midi"};

struct ChordAddress
{
    std::size_t section;
    std::size_t group;
    std::size_t chord;
};

std::optional<ChordAddress> addressOf(const ProgressionSource& source, int flatIndex)
{
    int index = 0;
    for (std::size_t section = 0; section < source.sections.size(); ++section)
        for (std::size_t group = 0; group < source.sections[section].groups.size(); ++group)
            for (std::size_t chord = 0; chord < source.sections[section].groups[group].chords.size(); ++chord)
                if (index++ == flatIndex)
                    return ChordAddress{section, group, chord};
    return std::nullopt;
}
}

ProgressionEditor::ProgressionEditor(PluginProcessor& processor, MetalLookAndFeel& theme)
    : audioProcessor(processor), lookAndFeel(theme)
{
    setTitle("Progression editor");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    ParameterControl::describe(text, "Progression",
                               "Chords such as Gm6:8, sections [A], repeats x2, a form ; A A B A, "
                               "key=Bb with Roman numerals ii7 V7 and scales such as Dm7(dorian)");
    text.onReturnKey = [this] { apply(); };
    ParameterControl::describe(applyButton, "Apply progression", "Parse and apply the progression text");
    applyButton.onClick = [this] { apply(); };

    for (int index = 0; index < static_cast<int>(kFactoryProgressions.size()); ++index)
    {
        const auto& progression = kFactoryProgressions[static_cast<std::size_t>(index)];
        factory.addItem(juce::String(progression.name) + "  " + progression.text, kFirstFactoryId + index);
    }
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

    ParameterControl::describe(transposeDown, "Transpose down", "Transpose the whole progression down one semitone");
    ParameterControl::describe(transposeUp, "Transpose up", "Transpose the whole progression up one semitone");
    ParameterControl::describe(numerals, "Roman numerals", "Show the chords as Roman numerals in the analysed key");
    ParameterControl::describe(formButton, "Form editor", "Arrange sections, form order and repeat counts");
    ParameterControl::describe(paletteButton, "Chord palette", "Insert a diatonic chord of the analysed key");
    ParameterControl::describe(importButton, "Import MIDI chords", "Detect the chords of a MIDI file");
    transposeDown.onClick = [this] { transpose(-kSemitone); };
    transposeUp.onClick = [this] { transpose(kSemitone); };
    numerals.setClickingTogglesState(true);
    numerals.onClick = [this] { setNumeralDisplay(numerals.getToggleState()); };
    formButton.onClick = [this] { showFormEditor(); };
    paletteButton.onClick = [this] { showChordPalette(); };
    importButton.onClick = [this] { chooseMidiFile(); };

    tileRow.setTitle("Chord tiles");
    tileView.setViewedComponent(&tileRow, false);
    tileView.setScrollBarsShown(false, true);
    tileView.setScrollBarThickness(kScrollBarThickness);

    for (juce::Component* component :
         {static_cast<juce::Component*>(&text), static_cast<juce::Component*>(&applyButton),
          static_cast<juce::Component*>(&factory), static_cast<juce::Component*>(&errorLabel),
          static_cast<juce::Component*>(&tileView), static_cast<juce::Component*>(&longer),
          static_cast<juce::Component*>(&shorter), static_cast<juce::Component*>(&remove),
          static_cast<juce::Component*>(&transposeDown), static_cast<juce::Component*>(&transposeUp),
          static_cast<juce::Component*>(&numerals), static_cast<juce::Component*>(&formButton),
          static_cast<juce::Component*>(&paletteButton), static_cast<juce::Component*>(&importButton)})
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
    script = ProgressionScript::parse(current.toStdString()).source;
    numerals.setToggleState(ProgressionScript::usesNumerals(script), juce::dontSendNotification);
    clearError();
    rebuildTiles();
    selected = std::min(selected, tileCount() - 1);
    selectTile(selected);
}

bool ProgressionEditor::apply()
{
    const auto parsed = ChordParser::parseProgression(text.getText().toStdString());
    if (parsed.error.has_value())
    {
        showError(juce::String(parsed.error->token), static_cast<int>(parsed.error->position));
        return false;
    }

    audioProcessor.setProgressionText(text.getText());
    refreshFromProcessor();
    clearError();
    return true;
}

bool ProgressionEditor::commit(const ProgressionSource& edited)
{
    const auto formatted = ProgressionScript::format(edited);
    const auto expanded = ProgressionScript::expand(edited);
    if (expanded.error.has_value())
    {
        showError(juce::String(expanded.error->token), static_cast<int>(expanded.error->position));
        return false;
    }
    audioProcessor.setProgressionText(juce::String(formatted));
    refreshFromProcessor();
    clearError();
    return true;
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
    const auto chords = ProgressionScript::chordsOf(script);
    for (std::size_t index = 0; index < chords.size(); ++index)
    {
        auto tileButton = std::make_unique<juce::TextButton>(juce::String(ProgressionScript::formatChord(*chords[index])));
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
    ProgressionSource edited = script;
    const auto address = addressOf(edited, selected);
    if (!address)
        return;

    auto& slot = edited.sections[address->section].groups[address->group].chords[address->chord].slot;
    slot.lengthInBeats = std::clamp(slot.lengthInBeats + delta, kMinimumLength, kMaximumLength);
    commit(edited);
}

void ProgressionEditor::deleteSelected()
{
    ProgressionSource edited = script;
    const auto address = addressOf(edited, selected);
    if (!address || tileCount() <= 1)
        return;

    auto& chords = edited.sections[address->section].groups[address->group].chords;
    chords.erase(chords.begin() + static_cast<std::ptrdiff_t>(address->chord));
    const int next = std::min(selected, tileCount() - 2);
    if (commit(edited))
        selectTile(next);
}

void ProgressionEditor::transpose(int semitones)
{
    commit(ProgressionScript::transposed(script, semitones));
}

void ProgressionEditor::setNumeralDisplay(bool showNumerals)
{
    const auto key = showNumerals ? std::optional<Key>(ProgressionScript::analysedKey(script)) : std::nullopt;
    commit(ProgressionScript::withNumerals(script, key));
    numerals.setToggleState(ProgressionScript::usesNumerals(script), juce::dontSendNotification);
}

void ProgressionEditor::insertChord(const ChordSlot& slot)
{
    ProgressionSource edited = script;
    if (edited.sections.empty())
        edited.sections.push_back(ScriptSection{{}, {ScriptGroup{}}});

    const auto address = addressOf(edited, selected);
    auto& section = address ? edited.sections[address->section] : edited.sections.back();
    if (section.groups.empty())
        section.groups.push_back(ScriptGroup{});
    auto& group = address ? section.groups[address->group] : section.groups.back();

    ScriptChord chord;
    chord.slot = slot;
    const auto chords = ProgressionScript::chordsOf(script);
    if (!chords.empty())
    {
        const auto* neighbour = address ? chords[static_cast<std::size_t>(selected)] : chords.back();
        chord.key = neighbour->key;
        chord.roman = neighbour->roman && neighbour->key.has_value();
    }
    const auto at = address ? group.chords.begin() + static_cast<std::ptrdiff_t>(address->chord + 1) : group.chords.end();
    group.chords.insert(at, chord);

    const int inserted = address ? selected + 1 : static_cast<int>(chords.size());
    if (commit(edited))
        selectTile(inserted);
}

bool ProgressionEditor::importChords(const Progression& imported)
{
    if (imported.slots.size() == 0)
    {
        errorLabel.setText("No chords found in the MIDI file", juce::dontSendNotification);
        return false;
    }
    if (!audioProcessor.setProgressionText(juce::String(ChordParser::formatProgression(imported))))
        return false;
    refreshFromProcessor();
    clearError();
    return true;
}

std::unique_ptr<juce::Component> ProgressionEditor::createFormEditor()
{
    juce::Component::SafePointer<ProgressionEditor> safeThis(this);
    return std::make_unique<FormEditor>(script, [safeThis](const ProgressionSource& edited) {
        if (safeThis != nullptr)
            safeThis->commit(edited);
    });
}

std::unique_ptr<juce::Component> ProgressionEditor::createChordPalette()
{
    juce::Component::SafePointer<ProgressionEditor> safeThis(this);
    return std::make_unique<ChordPalette>(ProgressionScript::analysedKey(script), ProgressionScript::usesNumerals(script),
                                          [safeThis](const ChordSlot& slot) {
                                              if (safeThis != nullptr)
                                                  safeThis->insertChord(slot);
                                          });
}

void ProgressionEditor::showFormEditor()
{
    juce::CallOutBox::launchAsynchronously(createFormEditor(), formButton.getScreenBounds(), nullptr);
}

void ProgressionEditor::showChordPalette()
{
    juce::CallOutBox::launchAsynchronously(createChordPalette(), paletteButton.getScreenBounds(), nullptr);
}

void ProgressionEditor::chooseMidiFile()
{
    midiChooser = std::make_unique<juce::FileChooser>("Import MIDI Chords", juce::File(), kMidiPattern);
    const int chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    juce::Component::SafePointer<ProgressionEditor> safeThis(this);
    midiChooser->launchAsync(chooserFlags, [safeThis](const juce::FileChooser& chooser) {
        const auto file = chooser.getResult();
        if (safeThis == nullptr || !file.existsAsFile())
            return;
        safeThis->importChords(MidiChordImport::detect(file));
    });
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
    importButton.setBounds(top.removeFromRight(kToolWidth));
    top.removeFromRight(kGap);
    paletteButton.setBounds(top.removeFromRight(kToolWidth));
    top.removeFromRight(kGap);
    formButton.setBounds(top.removeFromRight(kFormWidth));
    top.removeFromRight(kGap);
    numerals.setBounds(top.removeFromRight(kNumeralWidth));
    top.removeFromRight(kGap);
    transposeUp.setBounds(top.removeFromRight(kTransposeWidth));
    top.removeFromRight(kGap);
    transposeDown.setBounds(top.removeFromRight(kTransposeWidth));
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
