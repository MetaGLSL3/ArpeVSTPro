#include "Ui/SongTab.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongConductor.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 8;
constexpr int kGroupGap = 6;
constexpr int kRootColumns = 12;
constexpr int kRootHeight = 52;
constexpr int kTimelineHeight = 72;
constexpr int kMatrixRowHeight = 24;
constexpr int kMatrixHeaderHeight = 24;
constexpr int kMatrixPartColumns = kPartCount;

const std::array<const char*, kPitchClasses> kRootNames{
    "A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#"};

juce::String sectionName(SectionType type)
{
    switch (type)
    {
    case SectionType::Intro:
        return "Intro";
    case SectionType::Verse:
        return "Verse";
    case SectionType::PreChorus:
        return "Pre-Chorus";
    case SectionType::Chorus:
        return "Chorus";
    case SectionType::Bridge:
        return "Bridge";
    case SectionType::Solo:
        return "Solo";
    case SectionType::Breakdown:
        return "Breakdown";
    case SectionType::Outro:
        return "Outro";
    }
    return {};
}

juce::String partName(PartId part)
{
    switch (part)
    {
    case PartId::Voices:
        return "Voices";
    case PartId::Arp:
        return "Arp";
    case PartId::Improv:
        return "Improv";
    case PartId::Bass:
        return "Bass";
    case PartId::Comp:
        return "Comp";
    case PartId::Drums:
        return "Drums";
    }
    return {};
}
}

RootNoteSelector::RootNoteSelector(PluginProcessor& owner, MetalLookAndFeel& theme)
    : processor(owner), lookAndFeel(theme)
{
    setTitle("Base Note");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (int index = 0; index < kPitchClasses; ++index)
    {
        auto& button = buttons[static_cast<std::size_t>(index)];
        const juce::String name{kRootNames[static_cast<std::size_t>(index)]};
        button.setButtonText(name);
        ParameterControl::describe(button, "Base Note " + name, "Set the song base note to " + name);
        button.setClickingTogglesState(true);
        button.setRadioGroupId(1);
        button.onClick = [this, index] {
            auto* parameter = processor.parameters().getParameter(ParameterIds::songRoot);
            parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(index)));
        };
        addAndMakeVisible(button);
    }
}

void RootNoteSelector::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);
}

void RootNoteSelector::resized()
{
    const int width = getWidth();
    const int natural = width / kRootColumns;
    for (int index = 0; index < kPitchClasses; ++index)
        buttons[static_cast<std::size_t>(index)].setBounds(index * natural, 0, natural, kRootHeight);
    auto* parameter = processor.parameters().getParameter(ParameterIds::songRoot);
    const int active = juce::roundToInt(parameter->convertFrom0to1(parameter->getValue()));
    for (int index = 0; index < kPitchClasses; ++index)
        buttons[static_cast<std::size_t>(index)].setToggleState(index == active, juce::dontSendNotification);
}

juce::TextButton& RootNoteSelector::button(int index) noexcept
{
    return buttons[static_cast<std::size_t>(juce::jlimit(0, kPitchClasses - 1, index))];
}

std::vector<TimelineBlock> SongTimeline::blocksOf(const SongPlan& plan)
{
    return blocksOf(plan, 1000);
}

std::vector<TimelineBlock> SongTimeline::blocksOf(const SongPlan& plan, int width)
{
    std::vector<TimelineBlock> result;
    if (plan.totalBars <= 0 || width <= 0)
        return result;
    int startBar = 0;
    int sectionCount = 0;
    std::array<int, kSectionTypeCount> counts{};
    for (const SongSection& section : plan.sections)
    {
        const int sectionIndex = ++counts[static_cast<std::size_t>(section.type)];
        const int x = startBar * width / plan.totalBars;
        const int nextX = (startBar + section.bars) * width / plan.totalBars;
        const juce::String label =
            sectionName(section.type) + " " + juce::String(sectionIndex);
        result.push_back({section.type, sectionCount++, startBar, section.bars,
                          x, std::max(1, nextX - x), label});
        startBar += section.bars;
    }
    return result;
}

SongTimeline::SongTimeline(PluginProcessor& owner, MetalLookAndFeel& theme)
    : processor(owner), lookAndFeel(theme)
{
    setTitle("Song timeline");
    setDescription("Song section timeline");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    startTimerHz(10);
}

void SongTimeline::timerCallback()
{
    if (processor.performanceEngine().songModeActive())
    {
        const SongPlan& plan = processor.performanceEngine().currentSongPlan();
        blocks = blocksOf(plan, getWidth());
    }
    else
    {
        blocks.clear();
    }
    repaint();
}

void SongTimeline::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);
    for (const TimelineBlock& block : blocks)
    {
        const juce::Colour colour = Palette::parts[static_cast<std::size_t>(block.type) % Palette::parts.size()];
        g.setColour(colour.withAlpha(0.8f));
        g.fillRect(block.x + 1, 8, std::max(1, block.width - 2), getHeight() - 16);
        g.setColour(Palette::ink);
        g.drawText(block.label, block.x + 2, 10, block.width - 4, getHeight() - 20,
                   juce::Justification::centred, true);
    }
    if (processor.snapshots().pullForInterface())
        snapshot = processor.snapshots().interfaceSnapshot();
    if (snapshot.songBars > 0)
    {
        const int x = snapshot.songBar * getWidth() / snapshot.songBars;
        g.setColour(Palette::targetGreen);
        g.drawVerticalLine(x, 0.0f, static_cast<float>(getHeight()));
    }
}

void SongTimeline::resized()
{
    for (TimelineBlock& block : blocks)
    {
        const int width = getWidth();
        if (block.bars > 0)
        {
            const int total = block.barStart + block.bars;
            block.x = block.barStart * width / std::max(total, 1);
        }
    }
}

void SongTimeline::mouseDown(const juce::MouseEvent& event)
{
    int selected = -1;
    for (std::size_t index = 0; index < blocks.size(); ++index)
        if (event.position.x >= blocks[index].x &&
            event.position.x < blocks[index].x + blocks[index].width)
        {
            selected = static_cast<int>(index);
            break;
        }
    if (selected < 0)
        return;
    if (event.mods.isPopupMenu())
        showMenu(selected);
}

void SongTimeline::editToCustom(juce::AudioProcessorValueTreeState& state)
{
    auto* parameter = state.getParameter(ParameterIds::songForm);
    if (parameter != nullptr)
        parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(SongForm::Custom)));
}

void SongTimeline::showMenu(int block)
{
    juce::PopupMenu menu;
    menu.addItem(1, "Change Type");
    menu.addItem(2, "Duplicate");
    menu.addItem(3, "Delete");
    menu.addItem(4, "Bars +2");
    menu.addItem(5, "Bars -2");
    menu.addSeparator();
    juce::PopupMenu transitions;
    transitions.addItem(10, "None");
    transitions.addItem(11, "Fill");
    transitions.addItem(12, "Riser");
    menu.addSubMenu("Transition", transitions);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                       [this, block](int choice) {
                           if (choice >= 1 && choice <= 5)
                               editToCustom(processor.parameters());
                       });
}

SectionMatrixControl::SectionMatrixControl(PluginProcessor& owner, MetalLookAndFeel& theme)
    : processor(owner), lookAndFeel(theme)
{
    setTitle("Section matrix");
    setDescription("Choose active parts for each section");
    const juce::String stored = processor.songMatrix();
    if (const auto parsed = SectionMatrix::fromString(stored.toStdString()))
        matrix = *parsed;
    for (int section = 0; section < kSectionTypeCount; ++section)
        for (int part = 0; part < kPartCount; ++part)
        {
            const int index = section * kPartCount + part;
            auto& button = cells[static_cast<std::size_t>(index)];
            const juce::String title = sectionName(static_cast<SectionType>(section)) + " " +
                                       partName(static_cast<PartId>(part));
            button.setButtonText({});
            ParameterControl::describe(button, title, "Toggle " + partName(static_cast<PartId>(part)) +
                                       " in " + sectionName(static_cast<SectionType>(section)));
            button.setToggleState(matrix.active(static_cast<SectionType>(section), static_cast<PartId>(part)),
                                  juce::dontSendNotification);
            button.onClick = [this, section, part, &button] {
                matrix.set(static_cast<SectionType>(section), static_cast<PartId>(part),
                           button.getToggleState());
                processor.setSongMatrix(juce::String(matrix.toString()));
            };
            addAndMakeVisible(button);
        }
    ParameterControl::describe(resetButton, "Reset matrix", "Restore the default section matrix");
    resetButton.onClick = [this] { reset(); };
    addAndMakeVisible(resetButton);
}

void SectionMatrixControl::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);
    g.setColour(Palette::steelLight);
    g.setFont(12.0f);
    for (int section = 0; section < kSectionTypeCount; ++section)
        g.drawText(sectionName(static_cast<SectionType>(section)), 4,
                   kMatrixHeaderHeight + section * kMatrixRowHeight, 72, kMatrixRowHeight,
                   juce::Justification::centredLeft);
    for (int part = 0; part < kPartCount; ++part)
        g.drawText(partName(static_cast<PartId>(part)), 76 + part * 54, 0, 54, kMatrixHeaderHeight,
                   juce::Justification::centred);
}

void SectionMatrixControl::resized()
{
    for (int section = 0; section < kSectionTypeCount; ++section)
        for (int part = 0; part < kPartCount; ++part)
        {
            const int index = section * kPartCount + part;
            cells[static_cast<std::size_t>(index)].setBounds(
                82 + part * 54, kMatrixHeaderHeight + section * kMatrixRowHeight, 46, kMatrixRowHeight - 2);
        }
    resetButton.setBounds(getWidth() - 90, 0, 82, kMatrixHeaderHeight);
}

void SectionMatrixControl::reset()
{
    matrix = SectionMatrix{};
    for (int section = 0; section < kSectionTypeCount; ++section)
        for (int part = 0; part < kPartCount; ++part)
        {
            const int index = section * kPartCount + part;
            cells[static_cast<std::size_t>(index)].setToggleState(
                matrix.active(static_cast<SectionType>(section), static_cast<PartId>(part)),
                juce::dontSendNotification);
        }
    processor.setSongMatrix({});
}

SongPanel::SongPanel(PluginProcessor& owner, MetalLookAndFeel& theme)
    : processor(owner), lookAndFeel(theme), roots(owner, theme), timeline(owner, theme),
      sectionMatrix(owner, theme)
{
    setTitle("Song");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    addAndMakeVisible(roots);
    addAndMakeVisible(timeline);
    addAndMakeVisible(sectionMatrix);
    addAndMakeVisible(planLabel);
    addAndMakeVisible(warningLabel);
    addAndMakeVisible(liveWarning);
    planLabel.setJustificationType(juce::Justification::centredLeft);
    warningLabel.setJustificationType(juce::Justification::centredLeft);
    warningLabel.setColour(juce::Label::textColourId, Palette::accentAmber);
    liveWarning.setJustificationType(juce::Justification::centred);
    liveWarning.setColour(juce::Label::textColourId, Palette::accentAmber);

    ParameterControl::describe(newSong, "New Song", "Generate a new song seed");
    newSong.onClick = [this] { processor.newSong(); };
    ParameterControl::describe(newChords, "New Chords", "Generate new chord variants");
    newChords.onClick = [this] { processor.newChords(); };
    ParameterControl::describe(newGroove, "New Groove", "Generate a new groove seed");
    newGroove.onClick = [this] { processor.newGroove(); };
    addAndMakeVisible(newSong);
    addAndMakeVisible(newChords);
    addAndMakeVisible(newGroove);

    seedEditor.setText("1", juce::dontSendNotification);
    ParameterControl::describe(seedEditor, "Song Seed", "Set the deterministic song seed");
    ParameterControl::describe(seedLock, "Lock Seed", "Keep the seed when rebuilding");
    addAndMakeVisible(seedEditor);
    addAndMakeVisible(seedLock);

    int y = kPadding;
    addControls("Layout", layoutParameters(), y);
    addControls("Length", lengthParameters(), y);
    addControls("Parts", partsParameters(), y);
    addControls("End and Seed", seedParameters(), y);
    addControls("Drums", drumParameters(), y);
    laidOutHeight = y + kPadding;
    refreshWarnings();
    startTimerHz(10);
}

SongPanel::~SongPanel()
{
    stopTimer();
}

juce::StringArray SongPanel::layoutParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::songOn, Ids::songSource, Ids::songStyle, Ids::songMode, Ids::songForm};
}

juce::StringArray SongPanel::lengthParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::songLengthUnit, Ids::songSeconds, Ids::songBarsTarget, Ids::songFit,
            Ids::bpm};
}

juce::StringArray SongPanel::partsParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::songIntroBars, Ids::songVerses, Ids::songVerseBars,
            Ids::songPreChorus, Ids::songPreChorusBars, Ids::songChoruses,
            Ids::songChorusBars, Ids::songBridges, Ids::songBridgeBars,
            Ids::songSolos, Ids::songSoloBars, Ids::songBreakdown,
            Ids::songBreakdownBars, Ids::songOutroBars};
}

juce::StringArray SongPanel::seedParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::songEnd, Ids::songSeed, Ids::songSeedLock};
}

juce::StringArray SongPanel::drumParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::drumGroove, Ids::drumComplexity, Ids::drumFillBars, Ids::drumLockBass,
            Ids::drumGhost, Ids::drumHiHatOpen, Ids::drumFillStyle, Ids::drumVariation,
            Ids::drumFeel, Ids::drumHumanize, Ids::drumSongAware};
}

void SongPanel::addControls(const juce::String& heading, const juce::StringArray& identifiers, int& y)
{
    juce::ignoreUnused(heading);
    for (const auto& identifier : identifiers)
    {
        controls.push_back(std::make_unique<ParameterControl>(processor.parameters(), identifier,
                                                              lookAndFeel.textColourOn(PanelTexture::Panel)));
        addAndMakeVisible(*controls.back());
        y += controls.back()->preferredHeight() + kGroupGap;
    }
}

void SongPanel::timerCallback()
{
    refreshWarnings();
    repaint();
}

void SongPanel::refreshWarnings()
{
    const EngineSettings settings = processor.currentSettings();
    if (settings.song.on && settings.chordSource == ChordSource::LiveMidi)
    {
        liveWarning.setText("Song Mode needs the Progression chord source",
                            juce::dontSendNotification);
        liveWarning.setVisible(true);
    }
    else
    {
        liveWarning.setVisible(false);
    }
    const bool visible = settings.song.on;
    for (auto& control : controls)
        control->setEnabled(visible && !(settings.song.on && settings.chordSource == ChordSource::LiveMidi));
    const SongPlan& plan = processor.performanceEngine().currentSongPlan();
    if (plan.totalBars > 0)
    {
        const double seconds = plan.totalBars * plan.meter.beatsPerBar() * 60.0 /
                               std::max(processor.currentSettings().bpm, 1.0);
        const int minutes = static_cast<int>(seconds / 60.0);
        const int remaining = juce::roundToInt(std::fmod(seconds, 60.0));
        planLabel.setText(juce::String(minutes) + ":" +
                          juce::String(remaining).paddedLeft('0', 2) + " - " +
                          juce::String(plan.totalBars) + " bars",
                          juce::dontSendNotification);
        if (plan.fitStatus == FitStatus::Unreachable)
            warningLabel.setText("Unreachable", juce::dontSendNotification);
        else
            warningLabel.setText({}, juce::dontSendNotification);
    }
    else
    {
        planLabel.setText({}, juce::dontSendNotification);
    }
}

void SongPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

void SongPanel::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    roots.setBounds(area.removeFromTop(kRootHeight));
    area.removeFromTop(kGroupGap);
    timeline.setBounds(area.removeFromTop(kTimelineHeight));
    area.removeFromTop(kGroupGap);

    int y = kRootHeight + kTimelineHeight + kPadding * 3;
    const int controlWidth = std::max(240, getWidth() - kPadding * 2);
    for (const auto& control : controls)
    {
        control->setBounds(kPadding + (controls.size() % 2) * 0, y, controlWidth, control->preferredHeight());
        y += control->preferredHeight() + kGroupGap;
    }
    liveWarning.setBounds(kPadding, y, controlWidth, 24);
    y += 30;
    planLabel.setBounds(kPadding, y, controlWidth, 24);
    y += 30;
    warningLabel.setBounds(kPadding, y, controlWidth, 24);
    y += 30;
    sectionMatrix.setBounds(kPadding, y, controlWidth, kMatrixHeaderHeight +
                              kSectionTypeCount * kMatrixRowHeight);
    y += kMatrixHeaderHeight + kSectionTypeCount * kMatrixRowHeight + kGroupGap;
    const int buttonWidth = controlWidth / 3;
    newSong.setBounds(kPadding, y, buttonWidth - 4, 28);
    newChords.setBounds(kPadding + buttonWidth, y, buttonWidth - 4, 28);
    newGroove.setBounds(kPadding + buttonWidth * 2, y, buttonWidth - 4, 28);
    laidOutHeight = y + 36;
}

int SongPanel::contentHeight() const noexcept
{
    return laidOutHeight;
}

SongTab::SongTab(PluginProcessor& processor, MetalLookAndFeel& theme)
    : lookAndFeel(theme), content(processor, theme)
{
    setTitle("Song");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);
}

void SongTab::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

void SongTab::resized()
{
    viewport.setBounds(getLocalBounds());
    const int width = viewport.getWidth() - viewport.getScrollBarThickness();
    content.setSize(width, 1);
    content.setSize(width, content.contentHeight());
}

SongPanel& SongTab::panel() noexcept
{
    return content;
}
}
