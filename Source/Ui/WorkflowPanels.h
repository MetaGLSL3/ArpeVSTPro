#pragma once

#include <array>
#include <memory>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Plugin/Inspire.h"
#include "Plugin/PresetLibrary.h"

namespace arpe
{
class PluginProcessor;
class MidiLearn;

class PresetBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    static constexpr int kWidth = 680;
    static constexpr int kHeight = 440;

    explicit PresetBrowser(PluginProcessor& processor);
    ~PresetBrowser() override;

    void setSearch(const juce::String& text);
    void setCategory(const juce::String& category);
    void setTag(const juce::String& tag);
    void setSource(PresetSource source);
    void setFavouritesOnly(bool favouritesOnly);
    bool loadResult(int row);
    void toggleFavourite(int row);

    int resultCount() const noexcept { return static_cast<int>(results.size()); }
    const PresetInfo& result(int row) const { return results[static_cast<std::size_t>(row)]; }
    juce::TextButton& categoryButton(int index) noexcept { return *categoryButtons[static_cast<std::size_t>(index)]; }
    int categoryButtonCount() const noexcept { return static_cast<int>(categoryButtons.size()); }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent& event) override;
    void selectedRowsChanged(int lastRowSelected) override;
    juce::String getTooltipForRow(int row) override;

    void refresh();

    PluginProcessor& audioProcessor;
    PresetLibrary library;
    PresetQuery query;
    std::vector<PresetInfo> results;
    juce::TextEditor search;
    std::vector<std::unique_ptr<juce::TextButton>> categoryButtons;
    juce::ComboBox tagChoice;
    juce::ComboBox sourceChoice;
    juce::ToggleButton favouritesOnly{"Favourites"};
    juce::ListBox list;
    juce::TextButton loadButton{"Load"};
    juce::TextButton favouriteButton{"Favourite"};
};

class InspirePanel final : public juce::Component
{
public:
    static constexpr int kWidth = 240;
    static constexpr int kHeight = 224;

    explicit InspirePanel(PluginProcessor& processor);

    juce::ToggleButton& lockButton(InspireSection section) noexcept
    {
        return *lockButtons[static_cast<std::size_t>(section)];
    }
    juce::TextButton& inspireButton() noexcept { return inspireNow; }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    PluginProcessor& audioProcessor;
    std::array<std::unique_ptr<juce::ToggleButton>, kInspireSectionCount> lockButtons;
    juce::TextButton inspireNow{"Inspire"};
};

class MidiLearnMenu
{
public:
    enum Item
    {
        learnItem = 1,
        forgetItem
    };

    static juce::PopupMenu menuFor(const MidiLearn& learn, const juce::String& parameterId);
    static void handle(MidiLearn& learn, const juce::String& parameterId, int item);
    static juce::String targetOf(const juce::Component* component, const juce::AudioProcessorValueTreeState& state);
};
}
