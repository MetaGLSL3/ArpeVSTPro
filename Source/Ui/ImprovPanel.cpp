#include "Ui/ImprovPanel.h"

#include <cmath>

#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 8;
constexpr int kColumns = 3;
constexpr int kHeadingHeight = 22;
constexpr int kGroupGap = 6;
constexpr int kButtonHeight = 28;
constexpr int kHistoryHeight = 24;
constexpr int kHistoryColumns = 4;
constexpr int kButtonGap = 4;
constexpr int kRefreshHertz = 10;
constexpr int kNotesPerOctave = 12;
constexpr float kHeadingFontHeight = 15.0f;
constexpr float kHistoryFontHeight = 12.0f;
constexpr float kBlackKeyDepth = 0.6f;
constexpr float kRangeAlpha = 0.55f;
constexpr float kOutlineThickness = 1.0f;
constexpr std::array<bool, kNotesPerOctave> kBlackKeys{false, true, false, true, false, false,
                                                       true, false, true, false, true, false};

bool isBlack(int note) noexcept
{
    return kBlackKeys[static_cast<std::size_t>(note % kNotesPerOctave)];
}

int intValue(const juce::RangedAudioParameter& parameter)
{
    return juce::roundToInt(parameter.convertFrom0to1(parameter.getValue()));
}
}

RangeKeyboard::RangeKeyboard(juce::AudioProcessorValueTreeState& state) : parameters(state)
{
    setComponentID("improvRangeKeyboard");
    setTitle("Improv range keyboard");
    setDescription("Drag a key to move the nearest end of the improvisation range");
    setRepaintsOnMouseActivity(false);
}

int RangeKeyboard::low() const
{
    return intValue(*parameters.getParameter(ParameterIds::improvLow));
}

int RangeKeyboard::high() const
{
    return intValue(*parameters.getParameter(ParameterIds::improvHigh));
}

float RangeKeyboard::keyLeft(int note) const noexcept
{
    const float keyWidth = static_cast<float>(getWidth()) / static_cast<float>(kHighestKey - kLowestKey + 1);
    return static_cast<float>(note - kLowestKey) * keyWidth;
}

int RangeKeyboard::noteAt(float x) const noexcept
{
    const float keyWidth = static_cast<float>(getWidth()) / static_cast<float>(kHighestKey - kLowestKey + 1);
    if (keyWidth <= 0.0f)
        return kLowestKey;
    return juce::jlimit(kLowestKey, kHighestKey, kLowestKey + static_cast<int>(std::floor(x / keyWidth)));
}

void RangeKeyboard::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(Palette::steelLight);
    g.fillRect(bounds);

    const float keyWidth = bounds.getWidth() / static_cast<float>(kHighestKey - kLowestKey + 1);
    const int rangeLow = low();
    const int rangeHigh = high();
    for (int note = kLowestKey; note <= kHighestKey; ++note)
    {
        const float x = keyLeft(note);
        const bool black = isBlack(note);
        const float height = black ? bounds.getHeight() * kBlackKeyDepth : bounds.getHeight();
        if (black)
        {
            g.setColour(Palette::ink);
            g.fillRect(x, 0.0f, keyWidth, height);
        }
        if (note >= rangeLow && note <= rangeHigh)
        {
            g.setColour(Palette::improvMagenta.withAlpha(kRangeAlpha));
            g.fillRect(x, 0.0f, keyWidth, height);
        }
        if (!black && note % kNotesPerOctave == 0)
        {
            g.setColour(Palette::steelMid);
            g.drawVerticalLine(juce::roundToInt(x), 0.0f, bounds.getHeight());
        }
    }
    g.setColour(Palette::ink);
    g.drawRect(bounds, kOutlineThickness);
}

juce::RangedAudioParameter& RangeKeyboard::parameterNearest(int note) const
{
    const bool lower = std::abs(note - low()) <= std::abs(note - high());
    return *parameters.getParameter(lower ? ParameterIds::improvLow : ParameterIds::improvHigh);
}

void RangeKeyboard::dragTo(const juce::MouseEvent& event)
{
    if (dragged == nullptr)
        return;
    const int note = noteAt(event.position.x);
    dragged->setValueNotifyingHost(dragged->convertTo0to1(static_cast<float>(note)));
    repaint();
}

void RangeKeyboard::mouseDown(const juce::MouseEvent& event)
{
    dragged = &parameterNearest(noteAt(event.position.x));
    dragged->beginChangeGesture();
    dragTo(event);
}

void RangeKeyboard::mouseDrag(const juce::MouseEvent& event)
{
    dragTo(event);
}

void RangeKeyboard::mouseUp(const juce::MouseEvent&)
{
    if (dragged != nullptr)
        dragged->endChangeGesture();
    dragged = nullptr;
}

ImprovPanel::ImprovPanel(PluginProcessor& processor, MetalLookAndFeel& theme)
    : audioProcessor(processor), lookAndFeel(theme), keyboard(processor.parameters())
{
    setTitle("Improv panel");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    addGroup("Improviser", generalParameters());
    addGroup("Character", characterParameters());
    addGroup("Shape", shapeParameters());
    addGroup("Range", rangeParameters());
    addGroup("Interaction", interactionParameters());
    addGroup("Seed", seedParameters());

    addAndMakeVisible(keyboard);

    newIdea.setComponentID("newIdea");
    ParameterControl::describe(newIdea, "New Idea", "New Idea: pick a new random seed for a fresh solo");
    newIdea.onClick = [this] {
        audioProcessor.newIdea();
        refreshHistory();
    };
    addAndMakeVisible(newIdea);

    for (int index = 0; index < SeedHistory::kCapacity; ++index)
    {
        auto& button = history[static_cast<std::size_t>(index)];
        button.setComponentID("seedHistory" + juce::String(index + 1));
        ParameterControl::describe(button, "Seed history " + juce::String(index + 1),
                                   "Recall an earlier seed from the history");
        button.onClick = [this, index] {
            audioProcessor.recallSeed(index);
            refreshHistory();
        };
        addAndMakeVisible(button);
    }
    refreshHistory();
    startTimerHz(kRefreshHertz);
}

ImprovPanel::~ImprovPanel()
{
    stopTimer();
}

juce::StringArray ImprovPanel::generalParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::improvOn,      Ids::approach,       Ids::improvRate,  Ids::improvExpression,
            Ids::improvBuild,   Ids::pitchBendRange, Ids::improvBuildBars};
}

juce::StringArray ImprovPanel::characterParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::improvStyle, Ids::improvSafety, Ids::improvIntensity, Ids::improvCreativity, Ids::improvMotif,
            Ids::improvSyncopation, Ids::improvRhythmVariety, Ids::improvLeaps};
}

juce::StringArray ImprovPanel::shapeParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::improvArticulation, Ids::density, Ids::tension,    Ids::chromatic,
            Ids::phraseBars,         Ids::rest,    Ids::improvFeel, Ids::improvHumanize};
}

juce::StringArray ImprovPanel::rangeParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::improvLow, Ids::improvHigh};
}

juce::StringArray ImprovPanel::interactionParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::improvInteraction, Ids::tradeBars, Ids::harmonyInterval, Ids::leadInputChannel, Ids::splitNote};
}

juce::StringArray ImprovPanel::seedParameters()
{
    namespace Ids = ParameterIds;
    return {Ids::seedLock, Ids::seed};
}

void ImprovPanel::addGroup(const juce::String& title, const juce::StringArray& identifiers)
{
    Group group;
    group.heading = std::make_unique<juce::Label>(title, title);
    group.heading->setFont(juce::Font(juce::FontOptions(kHeadingFontHeight, juce::Font::bold)));
    group.heading->setColour(juce::Label::textColourId, lookAndFeel.textColourOn(PanelTexture::Panel));
    group.heading->setInterceptsMouseClicks(false, false);
    addAndMakeVisible(*group.heading);

    for (const auto& identifier : identifiers)
    {
        group.controls.push_back(std::make_unique<ParameterControl>(audioProcessor.parameters(), identifier,
                                                                    lookAndFeel.textColourOn(PanelTexture::Panel)));
        addAndMakeVisible(*group.controls.back());
    }
    groups.push_back(std::move(group));
}

juce::Button& ImprovPanel::historyButton(int index) noexcept
{
    return history[static_cast<std::size_t>(juce::jlimit(0, SeedHistory::kCapacity - 1, index))];
}

void ImprovPanel::refreshHistory()
{
    const auto& seeds = audioProcessor.seedHistory();
    for (int index = 0; index < SeedHistory::kCapacity; ++index)
    {
        auto& button = history[static_cast<std::size_t>(index)];
        const bool filled = index < seeds.size();
        button.setButtonText(filled ? juce::String(seeds.at(index)) : juce::String("-"));
        button.setEnabled(filled);
        button.setTooltip(filled ? "Recall seed " + juce::String(seeds.at(index))
                                 : juce::String("Recall an earlier seed from the history"));
    }
    shownSeed = audioProcessor.currentSeed();
}

void ImprovPanel::timerCallback()
{
    const auto* safety = audioProcessor.parameters().getParameter(ParameterIds::improvSafety);
    const bool strict = safety != nullptr && juce::roundToInt(safety->convertFrom0to1(safety->getValue())) == 0;
    for (const auto& group : groups)
        for (const auto& control : group.controls)
            if (control->control().getComponentID() == ParameterIds::chromatic)
                control->control().setEnabled(!strict);

    const int rangeLow = keyboard.low();
    const int rangeHigh = keyboard.high();
    if (rangeLow != shownLow || rangeHigh != shownHigh)
    {
        shownLow = rangeLow;
        shownHigh = rangeHigh;
        keyboard.repaint();
    }
    if (audioProcessor.currentSeed() != shownSeed)
        refreshHistory();
}

void ImprovPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

int ImprovPanel::layoutControls(const Group& group, juce::Rectangle<int> area, int y)
{
    group.heading->setBounds(area.getX(), y, area.getWidth(), kHeadingHeight);
    y += kHeadingHeight;

    const int columnWidth = area.getWidth() / kColumns;
    int column = 0;
    for (const auto& control : group.controls)
    {
        if (control->kind() == ParameterControl::Kind::Knob)
        {
            control->setBounds(area.getX() + column * columnWidth, y, columnWidth, control->preferredHeight());
            if (++column == kColumns)
            {
                column = 0;
                y += control->preferredHeight();
            }
            continue;
        }
        if (column != 0)
        {
            column = 0;
            y += ParameterControl::kKnobHeight;
        }
        control->setBounds(area.getX(), y, area.getWidth(), control->preferredHeight());
        y += control->preferredHeight();
    }
    if (column != 0)
        y += ParameterControl::kKnobHeight;
    return y;
}

void ImprovPanel::resized()
{
    const auto area = getLocalBounds().reduced(kPadding, 0);
    int y = kPadding;
    for (const auto& group : groups)
    {
        y = layoutControls(group, area, y);
        if (group.heading->getText() == "Range")
        {
            keyboard.setBounds(area.getX(), y, area.getWidth(), RangeKeyboard::kPreferredHeight);
            y += RangeKeyboard::kPreferredHeight;
        }
        y += kGroupGap;
    }

    newIdea.setBounds(area.getX(), y, area.getWidth(), kButtonHeight);
    y += kButtonHeight + kButtonGap;
    const int historyWidth = (area.getWidth() - (kHistoryColumns - 1) * kButtonGap) / kHistoryColumns;
    for (int index = 0; index < SeedHistory::kCapacity; ++index)
    {
        const int row = index / kHistoryColumns;
        const int column = index % kHistoryColumns;
        auto& button = history[static_cast<std::size_t>(index)];
        button.setBounds(area.getX() + column * (historyWidth + kButtonGap), y + row * (kHistoryHeight + kButtonGap),
                         historyWidth, kHistoryHeight);
    }
    const int historyRows = (SeedHistory::kCapacity + kHistoryColumns - 1) / kHistoryColumns;
    laidOutHeight = y + historyRows * (kHistoryHeight + kButtonGap) + kPadding;
}

ImprovTab::ImprovTab(PluginProcessor& processor, MetalLookAndFeel& theme) : lookAndFeel(theme), content(processor, theme)
{
    setTitle("Improv");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    viewport.setViewedComponent(&content, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);
}

void ImprovTab::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Panel, false);
}

void ImprovTab::resized()
{
    viewport.setBounds(getLocalBounds());
    const int width = viewport.getWidth() - viewport.getScrollBarThickness();
    content.setSize(width, 1);
    content.setSize(width, content.contentHeight());
}
}
