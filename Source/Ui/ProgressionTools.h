#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Theory/ProgressionScript.h"

namespace arpe
{
class FormEditor final : public juce::Component
{
public:
    using Change = std::function<void(const ProgressionSource&)>;

    static constexpr int kWidth = 560;
    static constexpr int kMaximumVisibleGroups = 6;

    FormEditor(ProgressionSource initial, Change onChange);

    void appendToForm(int sectionIndex);
    void removeFromForm(int formIndex);
    void clearForm();
    void setRepeats(int groupIndex, int repeats);

    const ProgressionSource& current() const noexcept { return source; }
    int sectionTileCount() const noexcept { return static_cast<int>(sectionTiles.size()); }
    juce::TextButton& sectionTile(int index) noexcept { return *sectionTiles[static_cast<std::size_t>(index)]; }
    int formTileCount() const noexcept { return static_cast<int>(formTiles.size()); }
    juce::TextButton& formTile(int index) noexcept { return *formTiles[static_cast<std::size_t>(index)]; }
    int repeatControlCount() const noexcept { return static_cast<int>(repeatControls.size()); }
    juce::Slider& repeatControl(int index) noexcept { return *repeatControls[static_cast<std::size_t>(index)]; }
    bool formAllowed() const noexcept;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct GroupAddress
    {
        std::size_t section;
        std::size_t group;
    };

    void rebuild();
    void rebuildSections();
    void rebuildForm();
    void rebuildRepeats();
    void publish();
    int preferredHeight() const noexcept;

    ProgressionSource source;
    Change changed;
    juce::Label sectionsLabel{{}, "Sections"};
    juce::Label formLabel{{}, "Form"};
    juce::Label repeatsLabel{{}, "Repeats"};
    juce::TextButton clearButton{"Clear"};
    juce::Component repeatList;
    juce::Viewport repeatView;
    std::vector<std::unique_ptr<juce::TextButton>> sectionTiles;
    std::vector<std::unique_ptr<juce::TextButton>> formTiles;
    std::vector<std::unique_ptr<juce::Label>> groupLabels;
    std::vector<std::unique_ptr<juce::Slider>> repeatControls;
    std::vector<GroupAddress> groups;
};

class ChordPalette final : public juce::Component
{
public:
    using Pick = std::function<void(const ChordSlot&)>;

    static constexpr int kWidth = 560;
    static constexpr int kHeight = 76;

    ChordPalette(Key key, bool numerals, Pick onPick);

    int chordCount() const noexcept { return static_cast<int>(buttons.size()); }
    juce::TextButton& chordButton(int index) noexcept { return *buttons[static_cast<std::size_t>(index)]; }
    juce::String keyName() const { return title.getText(); }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title;
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
};
}
