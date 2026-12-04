#include "Ui/HeaderBar.h"

#include <tuple>

#include "Plugin/MidiExport.h"
#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateSerializer.h"

namespace arpe
{
namespace
{
constexpr int kMargin = 12;
constexpr int kLogoSize = 52;
constexpr int kTitleWidth = 170;
constexpr int kPlaySize = 48;
constexpr int kHostSyncWidth = 110;
constexpr int kTempoLabelWidth = 44;
constexpr int kTempoWidth = 110;
constexpr int kPresetWidth = 180;
constexpr int kButtonWidth = 64;
constexpr int kSmallButtonWidth = 56;
constexpr int kArrowWidth = 28;
constexpr int kCompareWidth = 44;
constexpr int kCopyCompareWidth = 52;
constexpr int kTightGap = 4;
constexpr int kRowMargin = 5;
constexpr int kPreviousStep = -1;
constexpr int kNextStep = 1;
constexpr int kDragWidth = 44;
constexpr int kDragThreshold = 4;
const juce::String kMidiPattern{"*.mid"};
const juce::String kExportFileName{"ArpeVST Pro Export"};
const juce::String kCaptureFileName{"ArpeVST Pro Capture"};
constexpr int kControlHeight = 28;
constexpr int kAboutSize = 40;
constexpr int kGap = 10;
constexpr int kTempoTextWidth = 64;
constexpr float kTitleFontHeight = 26.0f;
constexpr float kIconInsetRatio = 0.22f;
constexpr float kDisabledOpacity = 0.5f;
constexpr float kPressOffset = 1.0f;
constexpr int kFirstPresetId = 1;
const juce::String kNoPresetsText{"No user presets"};
}

IconButton::IconButton(const juce::String& name, MetalLookAndFeel& theme, Icon offIcon, Icon onIcon)
    : juce::Button(name), lookAndFeel(theme), iconWhenOff(offIcon), iconWhenOn(onIcon)
{
}

void IconButton::paintButton(juce::Graphics& g, bool isHighlighted, bool isDown)
{
    lookAndFeel.drawButtonBackground(g, *this, Palette::steelLight, isHighlighted, isDown);
    const auto bounds = getLocalBounds().toFloat();
    auto iconArea = bounds.reduced(bounds.getHeight() * kIconInsetRatio);
    if (isDown)
        iconArea.translate(kPressOffset, kPressOffset);

    g.saveState();
    if (!isEnabled())
        g.setOpacity(kDisabledOpacity);
    lookAndFeel.drawIcon(g, getToggleState() ? iconWhenOn : iconWhenOff, iconArea);
    g.restoreState();
}

void PresetComboBox::showPopup()
{
    if (onPopup)
        onPopup();
    juce::ComboBox::showPopup();
}

HeaderBar::HeaderBar(PluginProcessor& processor, MetalLookAndFeel& theme)
    : audioProcessor(processor), lookAndFeel(theme), play("Play", theme, Icon::Play, Icon::Stop),
      hostSync(processor.parameters(), ParameterIds::hostSync, theme.textColourOn(PanelTexture::Header)),
      about("About", theme, Icon::Info, Icon::Info)
{
    setTitle("Header");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    play.setClickingTogglesState(true);
    play.setComponentID(ParameterIds::play);
    ParameterControl::describe(play, "Play", "Play or stop the internal transport");

    tempoLabel.setText("BPM", juce::dontSendNotification);
    tempoLabel.setColour(juce::Label::textColourId, theme.textColourOn(PanelTexture::Header));
    tempoLabel.attachToComponent(&tempo, true);
    tempo.setSliderStyle(juce::Slider::LinearBar);
    tempo.setTextBoxStyle(juce::Slider::TextBoxLeft, false, kTempoTextWidth, kControlHeight);
    tempo.setColour(juce::Slider::trackColourId, Palette::accentAmber.withAlpha(kDisabledOpacity));
    tempo.setColour(juce::Slider::textBoxTextColourId, Palette::ink);
    tempo.setScrollWheelEnabled(true);
    tempo.setComponentID(ParameterIds::bpm);
    ParameterControl::describe(tempo, "Tempo", "Internal tempo in BPM, 40 to 240. Double-click resets.");

    presets.setTextWhenNothingSelected("Presets");
    presets.setTextWhenNoChoicesAvailable(kNoPresetsText);
    presets.onPopup = [this] { refreshPresets(); };
    presets.onChange = [this] { loadSelectedPreset(); };
    ParameterControl::describe(presets, "User presets", "User presets in Documents/ArpeVST Pro/Presets");

    ParameterControl::describe(save, "Save preset", "Save the current settings as a preset file");
    ParameterControl::describe(load, "Load preset", "Load a preset file");
    ParameterControl::describe(panic, "Panic", "Release every sounding note");
    ParameterControl::describe(about, "About", "About ArpeVST Pro");

    presets.setComponentID("presets");
    save.setComponentID("save");
    load.setComponentID("load");
    panic.setComponentID("panic");
    about.setComponentID("about");
    exportButton.setComponentID("exportMidi");
    dragHandle.setComponentID("dragMidi");
    captureButton.setComponentID("capture");
    ParameterControl::describe(exportButton, "Export MIDI", "Save the progression as a MIDI file");
    ParameterControl::describe(dragHandle, "Drag MIDI", "Drag the progression as a MIDI file into the host");
    ParameterControl::describe(captureButton, "Capture",
                               "Save the last 64 bars that played, or drag them into the host");
    for (auto [button, id, title, tip] :
         {std::tuple{&previousPreset, "previousPreset", "Previous preset", "Load the previous preset"},
          std::tuple{&nextPreset, "nextPreset", "Next preset", "Load the next preset"},
          std::tuple{&browse, "browsePresets", "Preset browser", "Browse factory and user presets by category"},
          std::tuple{&undoButton, "undo", "Undo", "Undo the last edit (Ctrl+Z)"},
          std::tuple{&redoButton, "redo", "Redo", "Redo the last undone edit (Ctrl+Y)"},
          std::tuple{&compare, "compare", "Compare A/B", "Switch between the A and B settings"},
          std::tuple{&copyCompare, "copyCompare", "Copy A to B", "Copy the A settings into B"},
          std::tuple{&inspireButton, "inspire", "Inspire", "Randomise the unlocked sections"}})
    {
        button->setComponentID(id);
        ParameterControl::describe(*button, title, tip);
        addAndMakeVisible(*button);
    }
    previousPreset.onClick = [this] { audioProcessor.loadNeighbourPreset(kPreviousStep); };
    nextPreset.onClick = [this] { audioProcessor.loadNeighbourPreset(kNextStep); };
    browse.onClick = [this] {
        if (onBrowse)
            onBrowse();
    };
    inspireButton.onClick = [this] {
        if (onInspire)
            onInspire();
    };
    undoButton.onClick = [this] {
        audioProcessor.undo();
        refreshWorkflow();
    };
    redoButton.onClick = [this] {
        audioProcessor.redo();
        refreshWorkflow();
    };
    compare.onClick = [this] {
        audioProcessor.switchCompare();
        refreshWorkflow();
    };
    copyCompare.onClick = [this] {
        audioProcessor.copyAToB();
        refreshWorkflow();
    };
    exportButton.onClick = [this] { exportMidi(); };
    captureButton.onClick = [this] { exportCapture(); };
    dragHandle.makeFile = [this] { return exportToTemporaryFile(); };
    captureButton.makeFile = [this] { return captureToTemporaryFile(); };

    save.onClick = [this] { audioProcessor.savePresetAsync(); };
    load.onClick = [this] { audioProcessor.loadPresetAsync(); };
    panic.onClick = [this] { audioProcessor.requestPanic(); };
    about.onClick = [this] {
        if (onAbout)
            onAbout();
    };

    for (juce::Component* component : {static_cast<juce::Component*>(&play), static_cast<juce::Component*>(&hostSync),
                                       static_cast<juce::Component*>(&tempo), static_cast<juce::Component*>(&presets),
                                       static_cast<juce::Component*>(&save), static_cast<juce::Component*>(&load),
                                       static_cast<juce::Component*>(&panic), static_cast<juce::Component*>(&about),
                                       static_cast<juce::Component*>(&exportButton),
                                       static_cast<juce::Component*>(&dragHandle),
                                       static_cast<juce::Component*>(&captureButton)})
        addAndMakeVisible(component);

    auto& state = processor.parameters();
    playAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(state, ParameterIds::play, play);
    tempoAttachment =
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(state, ParameterIds::bpm, tempo);
    const auto* bpm = state.getParameter(ParameterIds::bpm);
    tempo.setDoubleClickReturnValue(true, static_cast<double>(bpm->convertFrom0to1(bpm->getDefaultValue())));
    refreshPresets();
    refreshWorkflow();
}

void HeaderBar::refreshWorkflow()
{
    undoButton.setEnabled(audioProcessor.canUndo());
    redoButton.setEnabled(audioProcessor.canRedo());
    const bool onA = audioProcessor.compareSlot() == PluginProcessor::CompareSlot::A;
    compare.setButtonText(onA ? "A" : "B");
}

HeaderBar::~HeaderBar()
{
    playAttachment.reset();
    tempoAttachment.reset();
}

void HeaderBar::refreshPresets()
{
    presetFiles = StateSerializer::presetFolder().findChildFiles(juce::File::findFiles, false,
                                                                 "*" + StateSerializer::presetExtension);
    presetFiles.sort();
    presets.clear(juce::dontSendNotification);
    for (int index = 0; index < presetFiles.size(); ++index)
        presets.addItem(presetFiles.getReference(index).getFileNameWithoutExtension(), kFirstPresetId + index);
}

void HeaderBar::loadSelectedPreset()
{
    const int index = presets.getSelectedId() - kFirstPresetId;
    if (index >= 0 && index < presetFiles.size())
        audioProcessor.loadPreset(presetFiles.getReference(index));
}

void HeaderBar::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Header);
    const auto logoArea = juce::Rectangle<int>(kMargin, (getHeight() - kLogoSize) / 2, kLogoSize, kLogoSize);
    lookAndFeel.drawLogo(g, logoArea.toFloat());

    g.setColour(lookAndFeel.textColourOn(PanelTexture::Header));
    g.setFont(juce::Font(juce::FontOptions(kTitleFontHeight, juce::Font::bold)));
    g.drawText(JucePlugin_Name, logoArea.getRight() + kGap, 0, kTitleWidth, getHeight(),
               juce::Justification::centredLeft);
}

void HeaderBar::resized()
{
    const int centreY = getHeight() / 2;
    int x = kMargin + kLogoSize + kGap + kTitleWidth + kGap;

    play.setBounds(x, centreY - kPlaySize / 2, kPlaySize, kPlaySize);
    x += kPlaySize + kGap;
    hostSync.setBounds(x, centreY - ParameterControl::kToggleHeight / 2, kHostSyncWidth,
                       ParameterControl::kToggleHeight);
    x += kHostSyncWidth + kGap;
    const int rowStart = x;

    const int topY = kRowMargin;
    x += kTempoLabelWidth;
    tempo.setBounds(x, topY, kTempoWidth, kControlHeight);
    x += kTempoWidth + kGap;
    previousPreset.setBounds(x, topY, kArrowWidth, kControlHeight);
    x += kArrowWidth + kTightGap;
    presets.setBounds(x, topY, kPresetWidth, kControlHeight);
    x += kPresetWidth + kTightGap;
    nextPreset.setBounds(x, topY, kArrowWidth, kControlHeight);
    x += kArrowWidth + kGap;
    for (juce::Button* button : {static_cast<juce::Button*>(&browse), static_cast<juce::Button*>(&save),
                                 static_cast<juce::Button*>(&load)})
    {
        button->setBounds(x, topY, kButtonWidth, kControlHeight);
        x += kButtonWidth + kGap;
    }

    const int bottomY = getHeight() - kRowMargin - kControlHeight;
    x = rowStart;
    undoButton.setBounds(x, bottomY, kSmallButtonWidth, kControlHeight);
    x += kSmallButtonWidth + kTightGap;
    redoButton.setBounds(x, bottomY, kSmallButtonWidth, kControlHeight);
    x += kSmallButtonWidth + kGap;
    compare.setBounds(x, bottomY, kCompareWidth, kControlHeight);
    x += kCompareWidth + kTightGap;
    copyCompare.setBounds(x, bottomY, kCopyCompareWidth, kControlHeight);
    x += kCopyCompareWidth + kGap;
    for (juce::Button* button : {static_cast<juce::Button*>(&inspireButton), static_cast<juce::Button*>(&panic),
                                 static_cast<juce::Button*>(&exportButton), static_cast<juce::Button*>(&captureButton)})
    {
        button->setBounds(x, bottomY, kButtonWidth, kControlHeight);
        x += kButtonWidth + kGap;
    }
    dragHandle.setBounds(x, bottomY, kDragWidth, kControlHeight);

    about.setBounds(getWidth() - kMargin - kAboutSize, centreY - kAboutSize / 2, kAboutSize, kAboutSize);
}

void MidiDragSource::mouseDrag(const juce::MouseEvent& event)
{
    juce::TextButton::mouseDrag(event);
    if (dragging || event.getDistanceFromDragStart() < kDragThreshold || !makeFile)
        return;
    const auto file = makeFile();
    if (!file.existsAsFile())
        return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()}, false, this,
                                                               [this] { dragging = false; });
}

juce::File HeaderBar::exportToTemporaryFile()
{
    juce::MemoryBlock state;
    audioProcessor.getStateInformation(state);
    const auto score = MidiExport::render(state, MidiExport::chorusesOf(audioProcessor.currentSettings(),
                                                                         audioProcessor.parameters()));
    const auto file = MidiExport::temporaryFile(kExportFileName);
    return MidiFileExporter::write(score, file) ? file : juce::File();
}

juce::File HeaderBar::captureToTemporaryFile()
{
    audioProcessor.drainCapture();
    const auto score = MidiExport::capturedScore(audioProcessor.currentSettings(), audioProcessor.captureRecorder());
    const auto file = MidiExport::temporaryFile(kCaptureFileName);
    return MidiFileExporter::write(score, file) ? file : juce::File();
}

void HeaderBar::exportMidi()
{
    midiChooser = std::make_unique<juce::FileChooser>("Export MIDI", juce::File(), kMidiPattern);
    const int chooserFlags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::warnAboutOverwriting;
    midiChooser->launchAsync(chooserFlags, [this](const juce::FileChooser& chooser) {
        const auto file = chooser.getResult().withFileExtension(kMidiPattern.fromLastOccurrenceOf(".", true, false));
        if (file == juce::File())
            return;
        auto state = std::make_shared<juce::MemoryBlock>();
        audioProcessor.getStateInformation(*state);
        const int choruses = MidiExport::chorusesOf(audioProcessor.currentSettings(), audioProcessor.parameters());
        juce::Thread::launch([state, choruses, file] { MidiFileExporter::write(MidiExport::render(*state, choruses), file); });
    });
}

void HeaderBar::exportCapture()
{
    audioProcessor.drainCapture();
    auto score = std::make_shared<ExportScore>(
        MidiExport::capturedScore(audioProcessor.currentSettings(), audioProcessor.captureRecorder()));
    midiChooser = std::make_unique<juce::FileChooser>("Save Capture", juce::File(), kMidiPattern);
    const int chooserFlags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                             juce::FileBrowserComponent::warnAboutOverwriting;
    midiChooser->launchAsync(chooserFlags, [score](const juce::FileChooser& chooser) {
        const auto file = chooser.getResult().withFileExtension(kMidiPattern.fromLastOccurrenceOf(".", true, false));
        if (file != juce::File())
            MidiFileExporter::write(*score, file);
    });
}
}
