#include "Plugin/StandaloneMidiOutput.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace arpe
{
void sendToStandaloneMidiOutput(const juce::MidiBuffer& messages)
{
    auto* holder = juce::StandalonePluginHolder::getInstance();
    if (holder == nullptr)
        return;

    if (auto* output = holder->deviceManager.getDefaultMidiOutput())
        output->sendBlockOfMessagesNow(messages);
}

juce::PropertySet* standaloneSettings()
{
    auto* holder = juce::StandalonePluginHolder::getInstance();
    return holder != nullptr ? holder->settings.get() : nullptr;
}

juce::Array<juce::MidiDeviceInfo> midiOutputDevices()
{
    return juce::MidiOutput::getAvailableDevices();
}
}
