#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_core/juce_core.h>

namespace arpe
{
void sendToStandaloneMidiOutput(const juce::MidiBuffer& messages);
juce::PropertySet* standaloneSettings();
juce::Array<juce::MidiDeviceInfo> midiOutputDevices();
}
