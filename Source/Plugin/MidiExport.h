#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "Plugin/Midi/CaptureRecorder.h"
#include "Plugin/Midi/MidiFileExporter.h"
#include "Plugin/ParameterCache.h"

namespace arpe
{
class MidiExport
{
public:
    static constexpr double kRenderSampleRate = 48000.0;
    static constexpr int kRenderBlockSize = 512;

    static ExportScore scoreFor(const EngineSettings& settings, const juce::String& progressionText, int choruses);
    static ExportScore render(const juce::MemoryBlock& state, int choruses);
    static ExportScore capturedScore(const EngineSettings& settings, const CaptureRecorder& recorder);
    static int chorusesOf(const EngineSettings& settings, const juce::AudioProcessorValueTreeState& state);
    static juce::File temporaryFile(const juce::String& name);
    static double progressionBeats(const juce::String& progressionText);
};
}
