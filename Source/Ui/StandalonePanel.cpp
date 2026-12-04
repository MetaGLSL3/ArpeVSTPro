#include "Ui/StandalonePanel.h"

#include "Plugin/PluginProcessor.h"
#include "Plugin/StandaloneMidiOutput.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 10;
constexpr int kGap = 8;
constexpr int kNameWidth = 80;
constexpr int kDeviceWidth = 220;
constexpr int kSlotWidth = 220;
constexpr int kScanWidth = 160;
constexpr int kScanHeight = 28;
constexpr int kRefreshMilliseconds = 500;
constexpr int kGlobalItem = 1;
constexpr int kFirstDeviceItem = 2;
constexpr int kOpenEditorItem = 1;
constexpr int kBypassItem = 2;
constexpr int kRemoveItem = 3;
constexpr int kFirstInstrumentItem = 100;
const juce::String kGlobalOutputName{"Global MIDI Output"};
const juce::String kEmptySlot{"No Instrument"};

juce::String partName(PartId part)
{
    const std::array<const char*, kPartCount> names{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
    return names[indexOf(part)];
}
}

StandaloneRow::StandaloneRow(PluginProcessor& processor, PartId partId) : owner(processor), part(partId)
{
    name.setText(partName(part), juce::dontSendNotification);
    addAndMakeVisible(name);

    device.setComponentID(deviceId(part));
    ParameterControl::describe(device, partName(part) + " MIDI Output",
                               "Choose the MIDI output device of the " + partName(part) + " part");
    device.onChange = [this] { deviceChosen(); };
    addAndMakeVisible(device);

    slot.setComponentID(slotId(part));
    ParameterControl::describe(slot, partName(part) + " Instrument Slot",
                               "Load, open, bypass or remove the VST3 instrument of the " + partName(part) + " part");
    slot.onClick = [this] { showSlotMenu(); };
    addAndMakeVisible(slot);
    addAndMakeVisible(status);

    refreshDevices();
    refresh();
}

juce::String StandaloneRow::slotId(PartId part)
{
    return "hostedSlot" + partName(part);
}

juce::String StandaloneRow::deviceId(PartId part)
{
    return "midiOutput" + partName(part);
}

void StandaloneRow::refreshDevices()
{
    device.clear(juce::dontSendNotification);
    deviceIdentifiers.clear();
    device.addItem(kGlobalOutputName, kGlobalItem);
    for (const auto& info : midiOutputDevices())
    {
        device.addItem(info.name, kFirstDeviceItem + deviceIdentifiers.size());
        deviceIdentifiers.add(info.identifier);
    }
    const auto* router = owner.partMidiRouter();
    const auto current = router != nullptr ? router->deviceOf(part) : juce::String();
    const int index = deviceIdentifiers.indexOf(current);
    device.setSelectedId(index >= 0 ? kFirstDeviceItem + index : kGlobalItem, juce::dontSendNotification);
}

void StandaloneRow::deviceChosen()
{
    const int index = device.getSelectedId() - kFirstDeviceItem;
    owner.setPartMidiDevice(part, index >= 0 && index < deviceIdentifiers.size() ? deviceIdentifiers[index]
                                                                                 : juce::String());
}

void StandaloneRow::refresh()
{
    const auto* rack = owner.hostedInstruments();
    if (rack == nullptr)
        return;
    const auto view = rack->view(part);
    slot.setButtonText(view.loaded ? view.name : kEmptySlot);
    juce::String text = view.error;
    if (view.loaded && view.bypassed)
        text = "Bypassed";
    status.setText(text, juce::dontSendNotification);
    status.setTooltip(text);
}

void StandaloneRow::showSlotMenu()
{
    auto* rack = owner.hostedInstruments();
    auto* scanner = owner.pluginScanner();
    if (rack == nullptr || scanner == nullptr)
        return;
    const auto view = rack->view(part);
    juce::PopupMenu instruments;
    const auto found = scanner->instruments();
    for (int index = 0; index < found.size(); ++index)
        instruments.addItem(kFirstInstrumentItem + index, found[index].name + " (" + found[index].manufacturerName + ")");
    if (found.isEmpty())
        instruments.addItem(kFirstInstrumentItem - 1, "Scan for instruments first", false);

    juce::PopupMenu menu;
    menu.addSubMenu("Load", instruments);
    menu.addItem(kOpenEditorItem, "Open Editor", view.loaded);
    menu.addItem(kBypassItem, "Bypass", view.loaded, view.bypassed);
    menu.addItem(kRemoveItem, "Remove", view.loaded);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&slot),
                       [safe = juce::Component::SafePointer<StandaloneRow>(this)](int result) {
                           if (safe == nullptr || result == 0)
                               return;
                           auto* hosted = safe->owner.hostedInstruments();
                           if (result == kOpenEditorItem)
                               hosted->openEditor(safe->part);
                           else if (result == kBypassItem)
                               hosted->setBypassed(safe->part, !hosted->view(safe->part).bypassed);
                           else if (result == kRemoveItem)
                               hosted->remove(safe->part);
                           else if (result >= kFirstInstrumentItem)
                               safe->loadInstrument(result - kFirstInstrumentItem);
                           safe->refresh();
                       });
}

void StandaloneRow::loadInstrument(int index)
{
    const auto found = owner.pluginScanner()->instruments();
    if (index >= 0 && index < found.size())
        owner.hostedInstruments()->load(part, found[index]);
}

void StandaloneRow::resized()
{
    auto area = getLocalBounds();
    name.setBounds(area.removeFromLeft(kNameWidth));
    area.removeFromLeft(kGap);
    device.setBounds(area.removeFromLeft(kDeviceWidth));
    area.removeFromLeft(kGap);
    slot.setBounds(area.removeFromLeft(kSlotWidth));
    area.removeFromLeft(kGap);
    status.setBounds(area);
}

StandalonePanel::StandalonePanel(PluginProcessor& processor, MetalLookAndFeel& theme)
    : owner(processor), lookAndFeel(theme)
{
    setTitle("Standalone");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (int index = 0; index < kPartCount; ++index)
    {
        rows[static_cast<std::size_t>(index)] = std::make_unique<StandaloneRow>(processor, static_cast<PartId>(index));
        addAndMakeVisible(*rows[static_cast<std::size_t>(index)]);
    }
    scan.setButtonText("Scan Instruments");
    ParameterControl::describe(scan, "Scan Instruments", "Search the VST3 folders for instruments to host");
    scan.onClick = [this] { startScan(); };
    addAndMakeVisible(scan);
    addAndMakeVisible(scanStatus);
    startTimer(kRefreshMilliseconds);
}

StandalonePanel::~StandalonePanel()
{
    stopTimer();
}

void StandalonePanel::startScan()
{
    auto* scanner = owner.pluginScanner();
    if (scanner == nullptr)
        return;
    scanStatus.setText("Scanning...", juce::dontSendNotification);
    scanner->start([safe = juce::Component::SafePointer<StandalonePanel>(this)] {
        if (safe != nullptr)
            safe->scanStatus.setText(juce::String(safe->owner.pluginScanner()->instruments().size()) +
                                         " instruments found",
                                     juce::dontSendNotification);
    });
}

void StandalonePanel::timerCallback()
{
    for (auto& row : rows)
        row->refresh();
}

void StandalonePanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark);
}

void StandalonePanel::resized()
{
    auto area = getLocalBounds().reduced(kPadding);
    auto top = area.removeFromTop(kScanHeight);
    scan.setBounds(top.removeFromLeft(kScanWidth));
    top.removeFromLeft(kGap);
    scanStatus.setBounds(top);
    area.removeFromTop(kGap);
    for (auto& row : rows)
    {
        row->setBounds(area.removeFromTop(StandaloneRow::kHeight));
        area.removeFromTop(kGap);
    }
}
}
