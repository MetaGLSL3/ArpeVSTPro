#pragma once

#include <cstdint>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Core/Constants.h"
#include "Core/Parts/PartId.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class MidiRouting : std::uint8_t
{
    ByPart,
    ByVoice,
    SingleChannel,
    Custom
};

enum class OutputPart : std::uint8_t
{
    All,
    Voices,
    Arpeggio,
    Improvisation
};

enum class PartField : std::uint8_t
{
    Enabled,
    Mute,
    Solo,
    Channel,
    Transpose,
    Velocity,
    Program,
    BankMsb,
    BankLsb,
    Volume,
    Pan,
    Instrument,
    Level,
    PanInternal,
    Reverb,
    Delay
};

inline constexpr int kPartFieldCount = 16;

namespace ParameterIds
{
inline constexpr int kVersion = 1;
inline constexpr int kVersionTwo = 2;

inline constexpr const char* play = "play";
inline constexpr const char* hostSync = "hostSync";
inline constexpr const char* bpm = "bpm";
inline constexpr const char* chordSource = "chordSource";
inline constexpr const char* liveQuantize = "liveQuantize";
inline constexpr const char* voiceCount = "voiceCount";
inline constexpr const char* lowNote = "lowNote";
inline constexpr const char* highNote = "highNote";
inline constexpr const char* leadingMode = "leadingMode";
inline constexpr const char* temperature = "temperature";
inline constexpr const char* pathSpan = "pathSpan";
inline constexpr const char* pathRate = "pathRate";
inline constexpr const char* voicesOn = "voicesOn";
inline constexpr const char* arpOn = "arpOn";
inline constexpr const char* arpMode = "arpMode";
inline constexpr const char* arpRate = "arpRate";
inline constexpr const char* arpOctaves = "arpOctaves";
inline constexpr const char* arpGate = "arpGate";
inline constexpr const char* arpRatchet = "arpRatchet";
inline constexpr const char* arpVelocity = "arpVelocity";
inline constexpr const char* swing = "swing";
inline constexpr const char* improvOn = "improvOn";
inline constexpr const char* improvRate = "improvRate";
inline constexpr const char* density = "density";
inline constexpr const char* tension = "tension";
inline constexpr const char* chromatic = "chromatic";
inline constexpr const char* approach = "approach";
inline constexpr const char* phraseBars = "phraseBars";
inline constexpr const char* rest = "rest";
inline constexpr const char* improvLow = "improvLow";
inline constexpr const char* improvHigh = "improvHigh";
inline constexpr const char* seed = "seed";
inline constexpr const char* seedLock = "seedLock";
inline constexpr const char* routing = "routing";
inline constexpr const char* outputPart = "outputPart";
inline constexpr const char* synthOn = "synthOn";
inline constexpr const char* synthTone = "synthTone";
inline constexpr const char* volume = "volume";
inline constexpr const char* meter = "meter";
inline constexpr const char* improvSyncopation = "improvSyncopation";
inline constexpr const char* improvRhythmVariety = "improvRhythmVariety";
inline constexpr const char* improvCreativity = "improvCreativity";
inline constexpr const char* improvLeaps = "improvLeaps";
inline constexpr const char* improvMotif = "improvMotif";
inline constexpr const char* improvStyle = "improvStyle";
inline constexpr const char* improvSafety = "improvSafety";
inline constexpr const char* improvArticulation = "improvArticulation";
inline constexpr const char* improvFeel = "improvFeel";
inline constexpr const char* improvHumanize = "improvHumanize";
inline constexpr const char* improvExpression = "improvExpression";
inline constexpr const char* pitchBendRange = "pitchBendRange";
inline constexpr const char* improvIntensity = "improvIntensity";
inline constexpr const char* improvBuild = "improvBuild";
inline constexpr const char* improvBuildBars = "improvBuildBars";
inline constexpr const char* improvInteraction = "improvInteraction";
inline constexpr const char* tradeBars = "tradeBars";
inline constexpr const char* harmonyInterval = "harmonyInterval";
inline constexpr const char* leadInputChannel = "leadInputChannel";
inline constexpr const char* splitNote = "splitNote";
inline constexpr const char* bassStyle = "bassStyle";
inline constexpr const char* bassLow = "bassLow";
inline constexpr const char* bassHigh = "bassHigh";
inline constexpr const char* compVoicing = "compVoicing";
inline constexpr const char* compPattern = "compPattern";
inline constexpr const char* compLow = "compLow";
inline constexpr const char* compHigh = "compHigh";
inline constexpr const char* compDensity = "compDensity";
inline constexpr const char* drumGroove = "drumGroove";
inline constexpr const char* drumFillBars = "drumFillBars";
inline constexpr const char* drumComplexity = "drumComplexity";
inline constexpr const char* drumVariation = "drumVariation";
inline constexpr const char* drumFeel = "drumFeel";
inline constexpr const char* drumHumanize = "drumHumanize";
inline constexpr const char* drumSongAware = "drumSongAware";
inline constexpr const char* drumLockBass = "drumLockBass";
inline constexpr const char* drumGhost = "drumGhost";
inline constexpr const char* drumHiHatOpen = "drumHiHatOpen";
inline constexpr const char* drumFillStyle = "drumFillStyle";
inline constexpr const char* reverbSize = "reverbSize";
inline constexpr const char* reverbLevel = "reverbLevel";
inline constexpr const char* delayTime = "delayTime";
inline constexpr const char* delayFeedback = "delayFeedback";
inline constexpr const char* exportChoruses = "exportChoruses";
inline constexpr const char* songOn = "songOn";
inline constexpr const char* songSource = "songSource";
inline constexpr const char* songStyle = "songStyle";
inline constexpr const char* songRoot = "songRoot";
inline constexpr const char* songMode = "songMode";
inline constexpr const char* songForm = "songForm";
inline constexpr const char* songLengthUnit = "songLengthUnit";
inline constexpr const char* songSeconds = "songSeconds";
inline constexpr const char* songBarsTarget = "songBarsTarget";
inline constexpr const char* songFit = "songFit";
inline constexpr const char* songIntroBars = "songIntroBars";
inline constexpr const char* songVerses = "songVerses";
inline constexpr const char* songVerseBars = "songVerseBars";
inline constexpr const char* songPreChorus = "songPreChorus";
inline constexpr const char* songPreChorusBars = "songPreChorusBars";
inline constexpr const char* songChoruses = "songChoruses";
inline constexpr const char* songChorusBars = "songChorusBars";
inline constexpr const char* songBridges = "songBridges";
inline constexpr const char* songBridgeBars = "songBridgeBars";
inline constexpr const char* songSolos = "songSolos";
inline constexpr const char* songSoloBars = "songSoloBars";
inline constexpr const char* songBreakdown = "songBreakdown";
inline constexpr const char* songBreakdownBars = "songBreakdownBars";
inline constexpr const char* songOutroBars = "songOutroBars";
inline constexpr const char* songEnd = "songEnd";
inline constexpr const char* songSeed = "songSeed";
inline constexpr const char* songSeedLock = "songSeedLock";

juce::String voiceStyle(int voiceIndex);
juce::String part(PartId partId, PartField field);
}

enum class ParameterKind : std::uint8_t
{
    Toggle,
    Integer,
    Choice,
    Number
};

struct ParameterSpec
{
    juce::String id;
    juce::String name;
    ParameterKind kind;
    int version;
    float minimum;
    float maximum;
    float defaultValue;
    float interval;
    float skew;
    int decimals;
    juce::String label;
    juce::StringArray choices;
};

std::vector<ParameterSpec> parameterTable(bool synthOnByDefault, bool hostSyncByDefault);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(bool synthOnByDefault,
                                                                          bool hostSyncByDefault);
}
