#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace arpe
{
void sendToStandaloneMidiOutput(const juce::MidiBuffer& messages);
}
