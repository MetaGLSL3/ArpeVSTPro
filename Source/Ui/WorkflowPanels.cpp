#include "Ui/WorkflowPanels.h"

#include <random>

#include "Plugin/Midi/MidiLearn.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 8;
constexpr int kRowHeight = 28;
constexpr int kGap = 6;
constexpr int kCategoryWidth = 66;
constexpr int kTagWidth = 160;
constexpr int kSourceWidth = 120;
constexpr int kFavouritesWidth = 110;
constexpr int kButtonWidth = 90;
constexpr int kListRowHeight = 24;
constexpr int kAllId = 1;
constexpr int kCategoryRadioGroup = 1;
constexpr int kFirstTagId = 2;
constexpr int kFactoryId = 2;
constexpr int kUserId = 3;
constexpr float kRowFontHeight = 14.0f;
constexpr float kSelectedAlpha = 0.25f;
constexpr int kNameColumnRatio = 3;
const juce::String kAllLabel{"All"};
const juce::String kStar{juce::CharPointer_UTF8("\xe2\x98\x85 ")};

PresetSource sourceOfId(int id)
{
    if (id == kFactoryId)
        return PresetSource::Factory;
    if (id == kUserId)
        return PresetSource::User;
    return PresetSource::All;
}
}

PresetBrowser::PresetBrowser(PluginProcessor& processor)
    : audioProcessor(processor), library(processor.presetLibrary())
{
    setTitle("Preset browser");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    ParameterControl::describe(search, "Search presets", "Search names, tags, descriptions and authors");
    search.setTextToShowWhenEmpty("Search", juce::Colours::grey);
    search.onTextChange = [this] { setSearch(search.getText()); };
    addAndMakeVisible(search);

    auto addCategory = [this](const juce::String& label, const juce::String& category) {
        auto button = std::make_unique<juce::TextButton>(label);
        ParameterControl::describe(*button, "Category " + label, "Show the " + label + " presets");
        button->setClickingTogglesState(true);
        button->setRadioGroupId(kCategoryRadioGroup);
        button->onClick = [this, category] { setCategory(category); };
        addAndMakeVisible(*button);
        categoryButtons.push_back(std::move(button));
    };
    addCategory(kAllLabel, {});
    for (const auto& category : PresetLibrary::categories())
        addCategory(category, category);
    categoryButtons.front()->setToggleState(true, juce::dontSendNotification);

    ParameterControl::describe(tagChoice, "Tag", "Show only the presets with this tag");
    tagChoice.addItem(kAllLabel + " tags", kAllId);
    const auto tags = library.tags();
    for (int index = 0; index < tags.size(); ++index)
        tagChoice.addItem(tags[index], kFirstTagId + index);
    tagChoice.setSelectedId(kAllId, juce::dontSendNotification);
    tagChoice.onChange = [this] { setTag(tagChoice.getSelectedId() == kAllId ? juce::String() : tagChoice.getText()); };
    addAndMakeVisible(tagChoice);

    ParameterControl::describe(sourceChoice, "Source", "Show factory presets, user presets or both");
    sourceChoice.addItem("Factory and user", kAllId);
    sourceChoice.addItem("Factory", kFactoryId);
    sourceChoice.addItem("User", kUserId);
    sourceChoice.setSelectedId(kAllId, juce::dontSendNotification);
    sourceChoice.onChange = [this] { setSource(sourceOfId(sourceChoice.getSelectedId())); };
    addAndMakeVisible(sourceChoice);

    ParameterControl::describe(favouritesOnly, "Favourites only", "Show only your favourite presets");
    favouritesOnly.onClick = [this] { setFavouritesOnly(favouritesOnly.getToggleState()); };
    addAndMakeVisible(favouritesOnly);

    list.setTitle("Presets");
    list.setModel(this);
    list.setRowHeight(kListRowHeight);
    addAndMakeVisible(list);

    ParameterControl::describe(loadButton, "Load preset", "Load the selected preset");
    loadButton.onClick = [this] { loadResult(list.getSelectedRow()); };
    ParameterControl::describe(favouriteButton, "Favourite", "Add or remove the selected preset from the favourites");
    favouriteButton.onClick = [this] { toggleFavourite(list.getSelectedRow()); };
    addAndMakeVisible(loadButton);
    addAndMakeVisible(favouriteButton);

    refresh();
    setSize(kWidth, kHeight);
}

PresetBrowser::~PresetBrowser()
{
    list.setModel(nullptr);
}

void PresetBrowser::setSearch(const juce::String& text)
{
    query.text = text;
    refresh();
}

void PresetBrowser::setCategory(const juce::String& category)
{
    query.category = category;
    refresh();
}

void PresetBrowser::setTag(const juce::String& tag)
{
    query.tag = tag;
    refresh();
}

void PresetBrowser::setSource(PresetSource source)
{
    query.source = source;
    refresh();
}

void PresetBrowser::setFavouritesOnly(bool onlyFavourites)
{
    query.favouritesOnly = onlyFavourites;
    refresh();
}

bool PresetBrowser::loadResult(int row)
{
    if (row < 0 || row >= resultCount())
        return false;
    return audioProcessor.loadPreset(result(row).file);
}

void PresetBrowser::toggleFavourite(int row)
{
    if (row < 0 || row >= resultCount())
        return;
    const auto name = result(row).name;
    audioProcessor.setFavourite(name, !audioProcessor.favouritePresets().contains(name));
    refresh();
}

void PresetBrowser::refresh()
{
    results = library.filter(query, audioProcessor.favouritePresets());
    list.updateContent();
    list.repaint();
}

int PresetBrowser::getNumRows()
{
    return resultCount();
}

void PresetBrowser::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= resultCount())
        return;
    const auto& preset = result(row);
    if (selected)
        g.fillAll(findColour(juce::TextButton::buttonOnColourId).withAlpha(kSelectedAlpha));
    g.setColour(findColour(juce::ListBox::textColourId));
    g.setFont(juce::Font(juce::FontOptions(kRowFontHeight)));
    const bool favourite = audioProcessor.favouritePresets().contains(preset.name);
    const int nameWidth = width / kNameColumnRatio;
    g.drawText((favourite ? kStar : juce::String()) + preset.name, kPadding, 0, nameWidth, height,
               juce::Justification::centredLeft);
    g.drawText(preset.metadata.category + (preset.factory ? "" : " (user)"), kPadding + nameWidth, 0,
               kCategoryWidth * 2, height, juce::Justification::centredLeft);
    g.drawText(preset.metadata.description, kPadding + nameWidth + kCategoryWidth * 2, 0,
               width - nameWidth - kCategoryWidth * 2 - kPadding * 2, height, juce::Justification::centredLeft);
}

void PresetBrowser::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    loadResult(row);
}

void PresetBrowser::selectedRowsChanged(int lastRowSelected)
{
    loadButton.setEnabled(lastRowSelected >= 0);
    favouriteButton.setEnabled(lastRowSelected >= 0);
}

juce::String PresetBrowser::getTooltipForRow(int row)
{
    if (row < 0 || row >= resultCount())
        return {};
    const auto& metadata = result(row).metadata;
    return metadata.description + "\nTags: " + metadata.tags.joinIntoString(", ") + "\nAuthor: " + metadata.author;
}

void PresetBrowser::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void PresetBrowser::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    auto top = area.removeFromTop(kRowHeight);
    favouritesOnly.setBounds(top.removeFromRight(kFavouritesWidth));
    top.removeFromRight(kGap);
    sourceChoice.setBounds(top.removeFromRight(kSourceWidth));
    top.removeFromRight(kGap);
    tagChoice.setBounds(top.removeFromRight(kTagWidth));
    top.removeFromRight(kGap);
    search.setBounds(top);
    area.removeFromTop(kGap);

    auto categories = area.removeFromTop(kRowHeight);
    for (auto& button : categoryButtons)
    {
        button->setBounds(categories.removeFromLeft(kCategoryWidth));
        categories.removeFromLeft(kGap / 2);
    }
    area.removeFromTop(kGap);

    auto bottom = area.removeFromBottom(kRowHeight);
    loadButton.setBounds(bottom.removeFromRight(kButtonWidth));
    bottom.removeFromRight(kGap);
    favouriteButton.setBounds(bottom.removeFromRight(kButtonWidth));
    area.removeFromBottom(kGap);
    list.setBounds(area);
}

InspirePanel::InspirePanel(PluginProcessor& processor) : audioProcessor(processor)
{
    setTitle("Inspire");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (int index = 0; index < kInspireSectionCount; ++index)
    {
        const auto section = static_cast<InspireSection>(index);
        const auto name = Inspire::nameOf(section);
        auto button = std::make_unique<juce::ToggleButton>("Lock " + name);
        ParameterControl::describe(*button, "Lock " + name, "Keep the " + name + " settings when inspiring");
        button->setToggleState(processor.inspireLocks()[static_cast<std::size_t>(index)], juce::dontSendNotification);
        auto* raw = button.get();
        button->onClick = [this, section, raw] { audioProcessor.setInspireLock(section, raw->getToggleState()); };
        addAndMakeVisible(*button);
        lockButtons[static_cast<std::size_t>(index)] = std::move(button);
    }
    ParameterControl::describe(inspireNow, "Inspire", "Randomise the unlocked sections within musical limits");
    inspireNow.onClick = [this] { audioProcessor.inspire(std::random_device{}()); };
    addAndMakeVisible(inspireNow);
    setSize(kWidth, kHeight);
}

void InspirePanel::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void InspirePanel::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    for (auto& button : lockButtons)
    {
        button->setBounds(area.removeFromTop(kRowHeight));
        area.removeFromTop(kGap);
    }
    inspireNow.setBounds(area.removeFromTop(kRowHeight));
}

juce::PopupMenu MidiLearnMenu::menuFor(const MidiLearn& learn, const juce::String& parameterId)
{
    juce::PopupMenu menu;
    const auto mapping = learn.mappingOf(parameterId);
    const auto learnText = mapping.has_value() ? "MIDI Learn (CC " + juce::String(mapping->controller) + ", channel " +
                                                     juce::String(mapping->channel) + ")"
                                               : juce::String("MIDI Learn");
    menu.addItem(learnItem, learnText, true, learn.learningParameter() == parameterId);
    menu.addItem(forgetItem, "Forget", mapping.has_value());
    return menu;
}

void MidiLearnMenu::handle(MidiLearn& learn, const juce::String& parameterId, int item)
{
    if (item == learnItem)
        learn.learn(parameterId);
    else if (item == forgetItem)
        learn.forget(parameterId);
}

juce::String MidiLearnMenu::targetOf(const juce::Component* component, const juce::AudioProcessorValueTreeState& state)
{
    for (auto* current = component; current != nullptr; current = current->getParentComponent())
    {
        const auto id = current->getComponentID();
        if (id.isNotEmpty() && state.getParameter(id) != nullptr)
            return id;
    }
    return {};
}
}
