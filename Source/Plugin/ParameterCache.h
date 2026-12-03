#pragma once

#include <array>
#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Core/Constants.h"
#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Performance/Arpeggiator.h"
#include "Core/Performance/Improviser.h"
#include "Plugin/Parameters.h"

namespace arpe
{
struct EngineSettings
{
    bool play = false;
    bool hostSync = true;
    double bpm = 120.0;
    ChordSource chordSource = ChordSource::Progression;
    LiveQuantize liveQuantize = LiveQuantize::Quarter;
    VoicingSettings voicing{};
    PathSettings paths{};
    bool voicesOn = true;
    bool arpOn = true;
    ArpSettings arp{};
    bool improvOn = true;
    ImprovSettings improv{};
    MidiRouting routing = MidiRouting::ByPart;
    OutputPart outputPart = OutputPart::All;
    bool synthOn = true;
    float synthTone = 0.6f;
    float outputGain = 1.0f;
};

class ParameterCache
{
public:
    static constexpr int kMinimumRangeWidth = 24;

    explicit ParameterCache(const juce::AudioProcessorValueTreeState& state);

    EngineSettings build() const noexcept;

private:
    using Value = std::atomic<float>*;

    float read(Value value) const noexcept;
    bool readBool(Value value) const noexcept;
    int readInt(Value value) const noexcept;
    float readFraction(Value value) const noexcept;

    Value play;
    Value hostSync;
    Value bpm;
    Value chordSource;
    Value liveQuantize;
    Value voiceCount;
    Value lowNote;
    Value highNote;
    Value leadingMode;
    Value temperature;
    Value pathSpan;
    Value pathRate;
    std::array<Value, kMaxVoices> voiceStyles{};
    Value voicesOn;
    Value arpOn;
    Value arpMode;
    Value arpRate;
    Value arpOctaves;
    Value arpGate;
    Value arpRatchet;
    Value arpVelocity;
    Value swing;
    Value improvOn;
    Value improvRate;
    Value density;
    Value tension;
    Value chromatic;
    Value approach;
    Value phraseBars;
    Value rest;
    Value improvLow;
    Value improvHigh;
    Value seed;
    Value seedLock;
    Value routing;
    Value outputPart;
    Value synthOn;
    Value synthTone;
    Value volume;
};
}
