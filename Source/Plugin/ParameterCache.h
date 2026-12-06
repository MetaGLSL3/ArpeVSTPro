#pragma once

#include <array>
#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Core/Band/BassEngine.h"
#include "Core/Band/CompEngine.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Constants.h"
#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Performance/Arpeggiator.h"
#include "Core/Improv/ImprovSettings.h"
#include "Core/Parts/PartSettings.h"
#include "Core/Song/SongSettings.h"
#include "Core/Theory/Meter.h"
#include "Plugin/Parameters.h"
#include "Plugin/Sound/SoundSettings.h"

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
    ArpSettings arp{};
    ImprovSettings improv{};
    Meter meter{};
    BassSettings bass{};
    CompSettings comp{};
    DrumSettings drums{};
    PartSettingsSet parts{};
    MidiRouting routing = MidiRouting::ByPart;
    SoundSettings sound{};
    SongSettings song{};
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
    PartSettingsSet readParts() const noexcept;
    SongSettings readSong() const noexcept;

    Value play;
    Value hostSync;
    Value bpm;
    Value voicesOn;
    Value arpOn;
    Value improvOn;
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
    Value arpMode;
    Value arpRate;
    Value arpOctaves;
    Value arpGate;
    Value arpRatchet;
    Value arpVelocity;
    Value swing;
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
    Value meter;
    Value improvSyncopation;
    Value improvRhythmVariety;
    Value improvCreativity;
    Value improvLeaps;
    Value improvMotif;
    Value improvStyle;
    Value improvSafety;
    Value improvArticulation;
    Value improvFeel;
    Value improvHumanize;
    Value improvExpression;
    Value pitchBendRange;
    Value improvIntensity;
    Value improvBuild;
    Value improvBuildBars;
    Value improvInteraction;
    Value tradeBars;
    Value harmonyInterval;
    Value leadInputChannel;
    Value splitNote;
    Value bassStyle;
    Value bassLow;
    Value bassHigh;
    Value compVoicing;
    Value compPattern;
    Value compLow;
    Value compHigh;
    Value compDensity;
    Value drumGroove;
    Value drumFillBars;
    Value drumComplexity;
    Value drumVariation;
    Value drumFeel;
    Value drumHumanize;
    Value drumSongAware;
    Value drumLockBass;
    Value drumGhost;
    Value drumHiHatOpen;
    Value drumFillStyle;
    Value reverbSize;
    Value reverbLevel;
    Value delayTime;
    Value delayFeedback;
    Value songOn;
    Value songSource;
    Value songStyle;
    Value songRoot;
    Value songMode;
    Value songForm;
    Value songLengthUnit;
    Value songSeconds;
    Value songBarsTarget;
    Value songFit;
    Value songIntroBars;
    Value songVerses;
    Value songVerseBars;
    Value songPreChorus;
    Value songPreChorusBars;
    Value songChoruses;
    Value songChorusBars;
    Value songBridges;
    Value songBridgeBars;
    Value songSolos;
    Value songSoloBars;
    Value songBreakdown;
    Value songBreakdownBars;
    Value songOutroBars;
    Value songEnd;
    Value songSeed;
    Value songSeedLock;
    std::array<std::array<Value, kPartFieldCount>, kPartCount> partValues{};
};
}
