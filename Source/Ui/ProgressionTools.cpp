#include "Ui/ProgressionTools.h"

#include <algorithm>

#include "Core/Theory/ChordParser.h"
#include "Core/Theory/Note.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 8;
constexpr int kRowHeight = 28;
constexpr int kLabelWidth = 76;
constexpr int kTileWidth = 64;
constexpr int kTileGap = 4;
constexpr int kClearWidth = 64;
constexpr int kRepeatWidth = 96;
constexpr int kTextBoxWidth = 36;
constexpr int kFormRows = 2;
constexpr int kTitleWidth = 120;
constexpr double kRepeatStep = 1.0;
constexpr int kSingleRepeat = 1;

juce::String groupText(const ScriptSection& section, const ScriptGroup& group)
{
    juce::String text = section.name.empty() ? juce::String() : "[" + juce::String(section.name) + "] ";
    for (const auto& chord : group.chords)
        text << ProgressionScript::formatChord(chord) << " ";
    return text.trimEnd();
}

juce::String keyLabel(Key key)
{
    return juce::String(std::string(pitchClassName(key.root))) + (key.minor ? " minor" : " major");
}

void layoutRow(juce::Rectangle<int> row, std::vector<std::unique_ptr<juce::TextButton>>& tiles)
{
    for (auto& tile : tiles)
    {
        tile->setBounds(row.removeFromLeft(kTileWidth));
        row.removeFromLeft(kTileGap);
    }
}
}

FormEditor::FormEditor(ProgressionSource initial, Change onChange)
    : source(std::move(initial)), changed(std::move(onChange))
{
    setTitle("Form editor");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    ParameterControl::describe(clearButton, "Clear form", "Play the sections in written order");
    clearButton.onClick = [this] { clearForm(); };
    repeatView.setViewedComponent(&repeatList, false);
    repeatView.setScrollBarsShown(true, false);
    for (juce::Component* component :
         {static_cast<juce::Component*>(&sectionsLabel), static_cast<juce::Component*>(&formLabel),
          static_cast<juce::Component*>(&repeatsLabel), static_cast<juce::Component*>(&clearButton),
          static_cast<juce::Component*>(&repeatView)})
        addAndMakeVisible(component);
    rebuild();
}

bool FormEditor::formAllowed() const noexcept
{
    for (const auto& section : source.sections)
        if (section.name.empty())
            for (const auto& group : section.groups)
                if (!group.chords.empty())
                    return false;
    return true;
}

void FormEditor::appendToForm(int sectionIndex)
{
    std::vector<const ScriptSection*> named;
    for (const auto& section : source.sections)
        if (!section.name.empty())
            named.push_back(&section);
    if (!formAllowed() || sectionIndex < 0 || sectionIndex >= static_cast<int>(named.size()))
        return;
    source.form.push_back(named[static_cast<std::size_t>(sectionIndex)]->name);
    rebuildForm();
    publish();
}

void FormEditor::removeFromForm(int formIndex)
{
    if (formIndex < 0 || formIndex >= static_cast<int>(source.form.size()))
        return;
    source.form.erase(source.form.begin() + formIndex);
    rebuildForm();
    publish();
}

void FormEditor::clearForm()
{
    source.form.clear();
    rebuildForm();
    publish();
}

void FormEditor::setRepeats(int groupIndex, int repeats)
{
    if (groupIndex < 0 || groupIndex >= static_cast<int>(groups.size()))
        return;
    const auto address = groups[static_cast<std::size_t>(groupIndex)];
    auto& group = source.sections[address.section].groups[address.group];
    const int clamped = std::clamp(repeats, kSingleRepeat, ProgressionScript::kMaximumRepeats);
    if (group.repeats == clamped)
        return;
    group.repeats = clamped;
    repeatControl(groupIndex).setValue(clamped, juce::dontSendNotification);
    publish();
}

void FormEditor::publish()
{
    if (changed)
        changed(source);
}

void FormEditor::rebuild()
{
    rebuildSections();
    rebuildForm();
    rebuildRepeats();
    setSize(kWidth, preferredHeight());
    resized();
}

void FormEditor::rebuildSections()
{
    sectionTiles.clear();
    int index = 0;
    for (const auto& section : source.sections)
    {
        if (section.name.empty())
            continue;
        auto tile = std::make_unique<juce::TextButton>(juce::String(section.name));
        ParameterControl::describe(*tile, "Section " + juce::String(section.name),
                                   "Append section " + juce::String(section.name) + " to the form");
        tile->setEnabled(formAllowed());
        tile->onClick = [this, index] { appendToForm(index); };
        addAndMakeVisible(*tile);
        sectionTiles.push_back(std::move(tile));
        ++index;
    }
}

void FormEditor::rebuildForm()
{
    formTiles.clear();
    for (std::size_t index = 0; index < source.form.size(); ++index)
    {
        auto tile = std::make_unique<juce::TextButton>(juce::String(source.form[index]));
        const int position = static_cast<int>(index);
        ParameterControl::describe(*tile, "Form step " + juce::String(position + 1),
                                   "Remove this step from the form");
        tile->onClick = [this, position] { removeFromForm(position); };
        addAndMakeVisible(*tile);
        formTiles.push_back(std::move(tile));
    }
    clearButton.setEnabled(!source.form.empty());
    resized();
}

void FormEditor::rebuildRepeats()
{
    groupLabels.clear();
    repeatControls.clear();
    groups.clear();
    for (std::size_t sectionIndex = 0; sectionIndex < source.sections.size(); ++sectionIndex)
    {
        const auto& section = source.sections[sectionIndex];
        for (std::size_t groupIndex = 0; groupIndex < section.groups.size(); ++groupIndex)
        {
            const auto& group = section.groups[groupIndex];
            if (group.chords.empty())
                continue;
            const int position = static_cast<int>(groups.size());
            groups.push_back({sectionIndex, groupIndex});

            auto label = std::make_unique<juce::Label>(juce::String(), groupText(section, group));
            auto control = std::make_unique<juce::Slider>(juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft);
            ParameterControl::describe(*control, "Repeats " + juce::String(position + 1),
                                       "How many times these chords play");
            control->setRange(kSingleRepeat, ProgressionScript::kMaximumRepeats, kRepeatStep);
            control->setTextBoxStyle(juce::Slider::TextBoxLeft, false, kTextBoxWidth, kRowHeight);
            control->setValue(group.repeats, juce::dontSendNotification);
            auto* raw = control.get();
            control->onValueChange = [this, position, raw] { setRepeats(position, static_cast<int>(raw->getValue())); };
            repeatList.addAndMakeVisible(*label);
            repeatList.addAndMakeVisible(*control);
            groupLabels.push_back(std::move(label));
            repeatControls.push_back(std::move(control));
        }
    }
}

int FormEditor::preferredHeight() const noexcept
{
    const int visible = std::clamp(static_cast<int>(groups.size()), 1, kMaximumVisibleGroups);
    return kPadding * 2 + (kFormRows + 1 + visible) * kRowHeight + kTileGap * (kFormRows + 1);
}

void FormEditor::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void FormEditor::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    auto sectionRow = area.removeFromTop(kRowHeight);
    sectionsLabel.setBounds(sectionRow.removeFromLeft(kLabelWidth));
    layoutRow(sectionRow, sectionTiles);
    area.removeFromTop(kTileGap);

    auto formRow = area.removeFromTop(kRowHeight);
    formLabel.setBounds(formRow.removeFromLeft(kLabelWidth));
    clearButton.setBounds(formRow.removeFromRight(kClearWidth));
    layoutRow(formRow, formTiles);
    area.removeFromTop(kTileGap);

    repeatsLabel.setBounds(area.removeFromTop(kRowHeight).removeFromLeft(kLabelWidth));
    area.removeFromTop(kTileGap);
    repeatView.setBounds(area);

    const int listWidth = std::max(1, area.getWidth() - repeatView.getScrollBarThickness());
    repeatList.setSize(listWidth, std::max(1, static_cast<int>(groups.size()) * kRowHeight));
    for (std::size_t index = 0; index < repeatControls.size(); ++index)
    {
        auto row = juce::Rectangle<int>(0, static_cast<int>(index) * kRowHeight, listWidth, kRowHeight);
        repeatControls[index]->setBounds(row.removeFromRight(kRepeatWidth));
        groupLabels[index]->setBounds(row);
    }
}

ChordPalette::ChordPalette(Key key, bool numerals, Pick onPick)
{
    setTitle("Chord palette");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    title.setText(keyLabel(key), juce::dontSendNotification);
    addAndMakeVisible(title);
    for (const auto& slot : ProgressionScript::diatonicChords(key))
    {
        const auto name = numerals ? ProgressionScript::formatNumeral(slot, key) : ChordParser::formatChordSlot(slot);
        auto button = std::make_unique<juce::TextButton>(juce::String(name));
        ParameterControl::describe(*button, "Insert " + juce::String(name), "Insert this chord into the progression");
        button->onClick = [onPick, slot] {
            if (onPick)
                onPick(slot);
        };
        addAndMakeVisible(*button);
        buttons.push_back(std::move(button));
    }
    setSize(kWidth, kHeight);
}

void ChordPalette::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void ChordPalette::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    title.setBounds(area.removeFromTop(kRowHeight).removeFromLeft(kTitleWidth));
    layoutRow(area.removeFromTop(kRowHeight), buttons);
}
}
