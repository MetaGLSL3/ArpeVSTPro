#include "Ui/PluginEditor.h"

#include <algorithm>

#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/AboutPanel.h"
#include "Ui/WorkflowPanels.h"

namespace arpe
{
namespace
{
constexpr int kHeaderHeight = 72;
constexpr int kControlWidth = 300;
constexpr int kChordStripHeight = 48;
constexpr int kLegendWidth = 420;
constexpr int kRulerWidth = 56;
constexpr int kStageHeight = 480;
constexpr int kVoicePathHeight = 88;
constexpr int kProgressionHeight = 112;
constexpr int kStageTop = kHeaderHeight + kChordStripHeight;
constexpr int kVoicePathTop = kStageTop + kStageHeight;
constexpr int kProgressionTop = kVoicePathTop + kVoicePathHeight;
constexpr int kMainWidth = PluginEditor::kDefaultWidth - kControlWidth;
constexpr int kCanvasLeft = kControlWidth + kRulerWidth;
constexpr int kCanvasWidth = PluginEditor::kDefaultWidth - kCanvasLeft;
constexpr float kFullValue = 1.0f;
constexpr float kNoValue = 0.0f;
}

const juce::Rectangle<int> PluginEditor::headerArea{0, 0, kDefaultWidth, kHeaderHeight};
const juce::Rectangle<int> PluginEditor::controlArea{0, kHeaderHeight, kControlWidth, kDefaultHeight - kHeaderHeight};
const juce::Rectangle<int> PluginEditor::chordStripArea{kControlWidth, kHeaderHeight, kMainWidth - kLegendWidth,
                                                       kChordStripHeight};
const juce::Rectangle<int> PluginEditor::legendArea{PluginEditor::kDefaultWidth - kLegendWidth, kHeaderHeight,
                                                    kLegendWidth, kChordStripHeight};
const juce::Rectangle<int> PluginEditor::rulerArea{kControlWidth, kStageTop, kRulerWidth, kStageHeight};
const juce::Rectangle<int> PluginEditor::canvasArea{kCanvasLeft, kStageTop, kCanvasWidth, kStageHeight};
const juce::Rectangle<int> PluginEditor::voicePathArea{kControlWidth, kVoicePathTop, kMainWidth, kVoicePathHeight};
const juce::Rectangle<int> PluginEditor::progressionArea{kControlWidth, kProgressionTop, kMainWidth,
                                                         kProgressionHeight};

void PluginEditor::Layout::paint(juce::Graphics& g)
{
    g.setColour(Palette::well);
    g.fillRect(canvasArea);
}

PluginEditor::PluginEditor(PluginProcessor& processor)
    : juce::AudioProcessorEditor(processor), audioProcessor(processor), cache(processor.parameters()),
      header(processor, theme), controls(processor, theme), chords(theme), ruler(theme),
      voicePaths(processor.parameters(), theme), progression(processor, theme),
      canvas(processor.snapshots(), processor.parameters())
{
    const float initialScale = std::clamp(processor.uiScale(), kMinimumScale, kMaximumScale);
    setTitle(JucePlugin_Name);
    setWantsKeyboardFocus(true);
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    layout.setSize(kDefaultWidth, kDefaultHeight);
    header.setBounds(headerArea);
    controls.setBounds(controlArea);
    chords.setBounds(chordStripArea);
    legend.setBounds(legendArea);
    ruler.setBounds(rulerArea);
    voicePaths.setBounds(voicePathArea);
    progression.setBounds(progressionArea);
    canvas.setBounds(canvasArea);
    for (juce::Component* child : {static_cast<juce::Component*>(&header), static_cast<juce::Component*>(&controls),
                                   static_cast<juce::Component*>(&chords), static_cast<juce::Component*>(&legend),
                                   static_cast<juce::Component*>(&ruler),
                                   static_cast<juce::Component*>(&voicePaths),
                                   static_cast<juce::Component*>(&progression),
                                   static_cast<juce::Component*>(&canvas)})
        layout.addAndMakeVisible(child);
    addAndMakeVisible(layout);
    setLookAndFeel(&theme);

    header.onAbout = [this] { showAbout(); };
    header.onBrowse = [this] { showPresetBrowser(); };
    header.onInspire = [this] { showInspire(); };
    addMouseListener(&learnClicks, true);

    setResizable(true, true);
    setResizeLimits(juce::roundToInt(kDefaultWidth * kMinimumScale), juce::roundToInt(kDefaultHeight * kMinimumScale),
                    juce::roundToInt(kDefaultWidth * kMaximumScale), juce::roundToInt(kDefaultHeight * kMaximumScale));
    if (auto* aspectConstrainer = getConstrainer())
        aspectConstrainer->setFixedAspectRatio(kAspectRatio);

    setSize(juce::roundToInt(kDefaultWidth * initialScale), juce::roundToInt(kDefaultHeight * initialScale));

    refresh();
    startTimerHz(kRefreshHz);
}

PluginEditor::~PluginEditor()
{
    removeMouseListener(&learnClicks);
    stopTimer();
    if (aboutWindow != nullptr)
        delete aboutWindow.getComponent();
    setLookAndFeel(nullptr);
}

float PluginEditor::scale() const noexcept
{
    return static_cast<float>(getWidth()) / static_cast<float>(kDefaultWidth);
}

void PluginEditor::paint(juce::Graphics& g)
{
    g.fillAll(Palette::ink);
}

void PluginEditor::resized()
{
    if (getWidth() <= 0)
        return;

    const float factor = scale();
    layout.setTransform(juce::AffineTransform::scale(factor));
    audioProcessor.setUiScale(factor);
}

bool PluginEditor::keyPressed(const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    const bool redoKey = key == juce::KeyPress('y', command, 0) ||
                         key == juce::KeyPress('z', command | juce::ModifierKeys::shiftModifier, 0);
    if (key == juce::KeyPress('z', command, 0) || redoKey)
    {
        if (redoKey)
            audioProcessor.redo();
        else
            audioProcessor.undo();
        header.refreshWorkflow();
        return true;
    }

    if (key != juce::KeyPress::spaceKey || audioProcessor.wrapperType != juce::AudioProcessor::wrapperType_Standalone)
        return false;

    auto* play = audioProcessor.parameters().getParameter(ParameterIds::play);
    play->beginChangeGesture();
    play->setValueNotifyingHost(play->getValue() >= kFullValue ? kNoValue : kFullValue);
    play->endChangeGesture();
    return true;
}

void PluginEditor::LearnClicks::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu())
        return;
    const auto target = MidiLearnMenu::targetOf(event.eventComponent, owner.audioProcessor.parameters());
    if (target.isNotEmpty())
        owner.showMidiLearnMenu(target);
}

void PluginEditor::showMidiLearnMenu(const juce::String& parameterId)
{
    juce::PopupMenu::dismissAllActiveMenus();
    auto menu = MidiLearnMenu::menuFor(audioProcessor.midiLearn(), parameterId);
    juce::Component::SafePointer<PluginEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
                       [safeThis, parameterId](int item) {
                           if (safeThis != nullptr)
                               MidiLearnMenu::handle(safeThis->audioProcessor.midiLearn(), parameterId, item);
                       });
}

void PluginEditor::showPresetBrowser()
{
    juce::CallOutBox::launchAsynchronously(std::make_unique<PresetBrowser>(audioProcessor), header.getScreenBounds(),
                                           nullptr);
}

void PluginEditor::showInspire()
{
    juce::CallOutBox::launchAsynchronously(std::make_unique<InspirePanel>(audioProcessor), header.getScreenBounds(),
                                           nullptr);
}

void PluginEditor::timerCallback()
{
    audioProcessor.drainCapture();
    header.refreshWorkflow();
    refresh();
}

void PluginEditor::refresh()
{
    auto& publisher = audioProcessor.snapshots();
    if (publisher.pullForInterface())
        latest = publisher.interfaceSnapshot();

    const auto settings = cache.build();
    chords.update(latest);
    ruler.update(PitchAxis::fromRanges(settings.voicing.low, settings.voicing.high, settings.improv.low,
                                       settings.improv.high),
                 latest.voiceCount > 0 ? latest.currentChordMask : std::uint16_t{0});
    voicePaths.update(latest, settings.voicing.voiceCount);
    progression.refreshFromProcessor();
    legend.update(PartLegend::describe(audioProcessor));
    canvas.setRenderingActive(isShowing());
}

void PluginEditor::showAbout()
{
    if (aboutWindow != nullptr)
    {
        aboutWindow->toFront(true);
        return;
    }

    juce::DialogWindow::LaunchOptions options;
    auto* panel = new AboutPanel(theme);
    panel->setLookAndFeel(&theme);
    options.content.setOwned(panel);
    options.dialogTitle = "About " + juce::String(JucePlugin_Name);
    options.dialogBackgroundColour = Palette::ink;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.componentToCentreAround = this;
    aboutWindow = options.launchAsync();
}
}
