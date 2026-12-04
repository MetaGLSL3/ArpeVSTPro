#include "Plugin/Parameters.h"

#include <memory>

namespace arpe
{
namespace
{
constexpr float kMinimumBpm = 40.0f;
constexpr float kMaximumBpm = 240.0f;
constexpr float kBpmStep = 0.1f;
constexpr float kDefaultBpm = 120.0f;

constexpr int kDefaultVoiceCount = 4;
constexpr int kLowNoteMinimum = 24;
constexpr int kLowNoteMaximum = 72;
constexpr int kHighNoteMinimum = 60;
constexpr int kHighNoteMaximum = 108;

constexpr float kMinimumTemperature = 0.1f;
constexpr float kMaximumTemperature = 8.0f;
constexpr float kTemperatureSkew = 0.4f;
constexpr float kDefaultTemperature = 1.0f;
constexpr float kContinuous = 0.0f;

constexpr float kMinimumPathSpan = 0.125f;
constexpr float kMaximumPathSpan = 1.0f;
constexpr float kDefaultPathSpan = 0.25f;

constexpr float kNoPercent = 0.0f;
constexpr float kFullPercent = 100.0f;
constexpr float kMinimumGatePercent = 5.0f;
constexpr float kDefaultGatePercent = 70.0f;
constexpr float kMaximumSwingPercent = 75.0f;
constexpr float kMaximumRestPercent = 75.0f;
constexpr float kDefaultSwingPercent = 0.0f;
constexpr float kDefaultDensityPercent = 45.0f;
constexpr float kDefaultTensionPercent = 50.0f;
constexpr float kDefaultChromaticPercent = 20.0f;
constexpr float kDefaultRestPercent = 25.0f;
constexpr float kDefaultTonePercent = 60.0f;

constexpr int kMinimumOctaves = 1;
constexpr int kMaximumOctaves = 4;
constexpr int kDefaultOctaves = 2;
constexpr int kMinimumRatchet = 1;
constexpr int kMaximumRatchet = 4;
constexpr int kDefaultRatchet = 1;

constexpr int kMinimumPhraseBars = 1;
constexpr int kMaximumPhraseBars = 8;
constexpr int kDefaultPhraseBars = 2;

constexpr int kImprovLowMinimum = 36;
constexpr int kImprovLowMaximum = 84;
constexpr int kImprovLowDefault = 60;
constexpr int kImprovHighMinimum = 60;
constexpr int kImprovHighMaximum = 108;
constexpr int kImprovHighDefault = 96;

constexpr int kMinimumSeed = 0;
constexpr int kMaximumSeed = 9999;
constexpr int kDefaultSeed = 1;

constexpr float kMinimumVolumeDb = -60.0f;
constexpr float kMaximumVolumeDb = 6.0f;
constexpr float kDefaultVolumeDb = -12.0f;

constexpr int kProgressionSource = 0;
constexpr int kQuarterQuantize = 1;
constexpr int kResolutionRulesMode = 1;
constexpr int kSixteenthRate = 5;
constexpr int kEighthRate = 2;
constexpr int kAutoStyle = 0;
constexpr int kUpMode = 0;
constexpr int kAccent4Pattern = 1;
constexpr int kByPartRouting = 0;
constexpr int kAllParts = 0;

constexpr int kWholeDecimals = 0;
constexpr int kTenthDecimals = 1;
constexpr int kHundredthDecimals = 2;
constexpr int kThousandthDecimals = 3;

const juce::String kPercentLabel = "%";
const juce::String kDecibelLabel = "dB";
const juce::String kBpmLabel = "BPM";

juce::StringArray gridRateNames()
{
    return {"1/4", "1/4T", "1/8", "1/8D", "1/8T", "1/16", "1/16D", "1/16T", "1/32"};
}

juce::StringArray pathStyleNames()
{
    return {"Auto", "Direct", "Scale Walk", "Chromatic", "Approach", "Enclosure", "Suspension"};
}

juce::StringArray arpModeNames()
{
    return {"Up", "Down", "Up Down", "Down Up", "Converge", "Diverge", "As Played", "Random", "Pedal", "Voice Path"};
}

juce::StringArray velocityPatternNames()
{
    return {"Flat", "Accent 4", "Accent 3", "Ramp Up", "Ramp Down", "Human"};
}

juce::ParameterID idOf(const juce::String& identifier)
{
    return {identifier, ParameterIds::kVersion};
}

std::unique_ptr<juce::AudioParameterBool> boolParameter(const juce::String& identifier, const juce::String& name,
                                                         bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool>(idOf(identifier), name, defaultValue);
}

std::unique_ptr<juce::AudioParameterInt> intParameter(const juce::String& identifier, const juce::String& name,
                                                       int minimum, int maximum, int defaultValue)
{
    return std::make_unique<juce::AudioParameterInt>(idOf(identifier), name, minimum, maximum, defaultValue);
}

std::unique_ptr<juce::AudioParameterChoice> choiceParameter(const juce::String& identifier, const juce::String& name,
                                                             const juce::StringArray& choices, int defaultIndex)
{
    return std::make_unique<juce::AudioParameterChoice>(idOf(identifier), name, choices, defaultIndex);
}

std::unique_ptr<juce::AudioParameterFloat> floatParameter(const juce::String& identifier, const juce::String& name,
                                                           juce::NormalisableRange<float> range, float defaultValue,
                                                           int decimals, const juce::String& label = {})
{
    const auto format = [decimals](float value, int) { return juce::String(value, decimals); };
    return std::make_unique<juce::AudioParameterFloat>(
        idOf(identifier), name, range, defaultValue,
        juce::AudioParameterFloatAttributes().withLabel(label).withStringFromValueFunction(format));
}

std::unique_ptr<juce::AudioParameterFloat> percentParameter(const juce::String& identifier, const juce::String& name,
                                                             float minimum, float maximum, float defaultValue)
{
    return floatParameter(identifier, name, {minimum, maximum}, defaultValue, kWholeDecimals, kPercentLabel);
}
}

juce::String ParameterIds::voiceStyle(int voiceIndex)
{
    return "voice" + juce::String(voiceIndex + 1) + "Style";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(bool synthOnByDefault,
                                                                          bool hostSyncByDefault)
{
    namespace Ids = ParameterIds;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(boolParameter(Ids::play, "Play", false), boolParameter(Ids::hostSync, "Host Sync", hostSyncByDefault),
               floatParameter(Ids::bpm, "Tempo", {kMinimumBpm, kMaximumBpm, kBpmStep}, kDefaultBpm, kTenthDecimals,
                              kBpmLabel),
               choiceParameter(Ids::chordSource, "Chord Source", {"Progression", "Live MIDI"}, kProgressionSource),
               choiceParameter(Ids::liveQuantize, "Live Quantize", {"Off", "1/4", "1/2", "1 Bar"}, kQuarterQuantize));

    layout.add(intParameter(Ids::voiceCount, "Voices", kMinVoices, kMaxVoices, kDefaultVoiceCount),
               intParameter(Ids::lowNote, "Low Note", kLowNoteMinimum, kLowNoteMaximum, kDefaultLowNote),
               intParameter(Ids::highNote, "High Note", kHighNoteMinimum, kHighNoteMaximum, kDefaultHighNote),
               choiceParameter(Ids::leadingMode, "Voice Leading", {"Proximity", "Resolution Rules", "Probabilistic"},
                               kResolutionRulesMode),
               floatParameter(Ids::temperature, "Temperature",
                              {kMinimumTemperature, kMaximumTemperature, kContinuous, kTemperatureSkew},
                              kDefaultTemperature, kHundredthDecimals),
               floatParameter(Ids::pathSpan, "Path Span", {kMinimumPathSpan, kMaximumPathSpan}, kDefaultPathSpan,
                              kThousandthDecimals),
               choiceParameter(Ids::pathRate, "Path Rate", gridRateNames(), kSixteenthRate));

    for (int voice = 0; voice < kMaxVoices; ++voice)
        layout.add(choiceParameter(Ids::voiceStyle(voice), "Voice " + juce::String(voice + 1) + " Path",
                                   pathStyleNames(), kAutoStyle));

    layout.add(boolParameter(Ids::voicesOn, "Sustain Voices", true), boolParameter(Ids::arpOn, "Arpeggiator", true),
               choiceParameter(Ids::arpMode, "Arp Mode", arpModeNames(), kUpMode),
               choiceParameter(Ids::arpRate, "Arp Rate", gridRateNames(), kEighthRate),
               intParameter(Ids::arpOctaves, "Octaves", kMinimumOctaves, kMaximumOctaves, kDefaultOctaves),
               percentParameter(Ids::arpGate, "Gate", kMinimumGatePercent, kFullPercent, kDefaultGatePercent),
               intParameter(Ids::arpRatchet, "Ratchet", kMinimumRatchet, kMaximumRatchet, kDefaultRatchet),
               choiceParameter(Ids::arpVelocity, "Velocity Pattern", velocityPatternNames(), kAccent4Pattern),
               percentParameter(Ids::swing, "Swing", kNoPercent, kMaximumSwingPercent, kDefaultSwingPercent));

    layout.add(boolParameter(Ids::improvOn, "Improviser", false),
               choiceParameter(Ids::improvRate, "Improv Rate", gridRateNames(), kSixteenthRate),
               percentParameter(Ids::density, "Density", kNoPercent, kFullPercent, kDefaultDensityPercent),
               percentParameter(Ids::tension, "Tension", kNoPercent, kFullPercent, kDefaultTensionPercent),
               percentParameter(Ids::chromatic, "Chromaticism", kNoPercent, kFullPercent, kDefaultChromaticPercent),
               boolParameter(Ids::approach, "Target Next Chord", true),
               intParameter(Ids::phraseBars, "Phrase Length", kMinimumPhraseBars, kMaximumPhraseBars,
                            kDefaultPhraseBars),
               percentParameter(Ids::rest, "Rest", kNoPercent, kMaximumRestPercent, kDefaultRestPercent),
               intParameter(Ids::improvLow, "Improv Low", kImprovLowMinimum, kImprovLowMaximum, kImprovLowDefault),
               intParameter(Ids::improvHigh, "Improv High", kImprovHighMinimum, kImprovHighMaximum,
                            kImprovHighDefault),
               intParameter(Ids::seed, "Seed", kMinimumSeed, kMaximumSeed, kDefaultSeed),
               boolParameter(Ids::seedLock, "Lock Seed", true));

    layout.add(choiceParameter(Ids::routing, "MIDI Routing", {"By Part", "By Voice", "Single Channel"},
                               kByPartRouting),
               choiceParameter(Ids::outputPart, "Output Parts", {"All", "Voices", "Arp", "Improv"}, kAllParts),
               boolParameter(Ids::synthOn, "Preview Synth", synthOnByDefault),
               percentParameter(Ids::synthTone, "Tone", kNoPercent, kFullPercent, kDefaultTonePercent),
               floatParameter(Ids::volume, "Volume", {kMinimumVolumeDb, kMaximumVolumeDb}, kDefaultVolumeDb,
                              kTenthDecimals, kDecibelLabel));

    return layout;
}
}
