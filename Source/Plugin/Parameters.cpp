#include "Plugin/Parameters.h"

#include <array>
#include <memory>
#include <utility>

#include "Core/Band/BassEngine.h"
#include "Core/Band/CompEngine.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Song/SongSettings.h"
#include "Plugin/Midi/GeneralMidi.h"
#include "Plugin/Sound/InstrumentId.h"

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
constexpr float kLinearSkew = 1.0f;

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
constexpr float kDefaultSyncopationPercent = 35.0f;
constexpr float kDefaultRhythmVarietyPercent = 50.0f;
constexpr float kDefaultCreativityPercent = 50.0f;
constexpr float kDefaultLeapsPercent = 35.0f;
constexpr float kDefaultMotifPercent = 50.0f;
constexpr float kDefaultHumanizePercent = 30.0f;
constexpr float kFeelLimitMilliseconds = 20.0f;
constexpr int kNormalArticulation = 1;
constexpr int kMinimumBendRange = 1;
constexpr int kMaximumBendRange = 12;
constexpr int kDefaultBendRange = 2;
constexpr float kDefaultIntensityPercent = 50.0f;
constexpr int kMinimumBuildBars = 8;
constexpr int kMaximumBuildBars = 128;
constexpr int kDefaultBuildBars = 32;
constexpr int kDefaultTradeBarsIndex = 1;
constexpr int kMidiChannelCount = 16;
constexpr int kLowestMidiNote = 0;
constexpr int kHighestMidiNote = 127;
constexpr int kDefaultSplitNote = 60;
constexpr int kBassLowMinimum = 24;
constexpr int kBassLowMaximum = 48;
constexpr int kBassHighMinimum = 43;
constexpr int kBassHighMaximum = 72;
constexpr int kFollowStyleBass = 7;
constexpr int kCompLowMinimum = 40;
constexpr int kCompLowMaximum = 72;
constexpr int kCompHighMinimum = 60;
constexpr int kCompHighMaximum = 96;
constexpr int kRootlessAVoicing = 1;
constexpr int kFollowStyleComp = 8;
constexpr float kDefaultCompDensityPercent = 50.0f;
constexpr int kFollowStyleGroove = 12;
constexpr int kDefaultFillBarsIndex = 1;
constexpr float kDefaultComplexityPercent = 50.0f;
constexpr float kMaximumFeelMs = 20.0f;
const juce::String kMillisecondLabel = "ms";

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
constexpr int kFourFourMeter = static_cast<int>(MeterKind::FourFour);

constexpr int kMinimumPartChannel = 1;
constexpr int kMaximumPartChannel = 16;
constexpr std::array<int, kPartCount> kDefaultPartChannels{3, 1, 2, 4, 5, 10};
constexpr int kMaximumTranspose = 24;
constexpr float kMinimumVelocityScalePercent = 25.0f;
constexpr float kMaximumVelocityScalePercent = 150.0f;
constexpr float kDefaultVelocityScalePercent = 100.0f;
constexpr int kMaximumMidiData = 127;
constexpr int kDefaultMidiVolume = 100;
constexpr int kMinimumMidiPan = -64;
constexpr int kMaximumMidiPan = 63;
constexpr float kMinimumLevelDb = -60.0f;
constexpr float kMaximumLevelDb = 6.0f;
constexpr float kLevelStepDb = 0.1f;
constexpr float kInternalPanLimit = 100.0f;
constexpr float kDefaultReverbPercent = 15.0f;
constexpr float kDefaultRoomPercent = 50.0f;
constexpr float kDefaultReverbLevelPercent = 30.0f;
constexpr int kDottedEighthDelay = 1;
constexpr float kMaximumFeedbackPercent = 90.0f;
constexpr float kDefaultFeedbackPercent = 35.0f;
constexpr int kMinimumChoruses = 1;
constexpr int kMaximumChoruses = 16;
constexpr int kPopStyle = 6;
constexpr int kRootChoiceOfC = 3;
constexpr int kVerseChorusBridgeForm = 1;
constexpr int kDefaultSongSeconds = 180;
constexpr int kDefaultSongBarsTarget = 96;
constexpr int kDefaultSongVerses = 2;
constexpr int kDefaultSongChoruses = 3;
constexpr int kDefaultSongBridges = 1;
constexpr int kDefaultSongSolos = 1;
constexpr int kDefaultSongSeed = 1;
constexpr float kWholeStep = 1.0f;
constexpr int kFourBarsOfIntroOrOutro = 2;
constexpr int kEightBarsOfSection = 1;
constexpr int kFourBarsOfPreChorus = 1;

constexpr int kWholeDecimals = 0;
constexpr int kTenthDecimals = 1;
constexpr int kHundredthDecimals = 2;
constexpr int kThousandthDecimals = 3;

const juce::String kPercentLabel = "%";
const juce::String kMillisecondsLabel = " ms";
const juce::String kDecibelLabel = "dB";
const juce::String kBpmLabel = "BPM";
const juce::String kNoLabel;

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

juce::StringArray improvStyleNames()
{
    return {"Bebop", "Ballad", "Blues", "Modal", "Latin", "Funk", "Pop", "Rock", "Ambient", "Classical", "Cinematic", "Lo-Fi"};
}

juce::StringArray bassStyleNames()
{
    return {"Walking", "Two-Feel", "Root Eighths", "Bossa", "Tumbao", "Funk", "Pedal", "Follow Style"};
}

juce::StringArray compVoicingNames()
{
    return {"Shell", "Rootless A", "Rootless B", "Close", "Drop 2", "Quartal", "Triad"};
}

juce::StringArray compPatternNames()
{
    return {"Sustained", "Charleston", "Swing Comp",      "Bossa",       "Pop Eighths",
            "Stabs",     "Offbeat Skank", "Arpeggiated Pad", "Follow Style"};
}

juce::StringArray improvSafetyNames()
{
    return {"Strict", "Resolved Chromatic", "Free"};
}

juce::StringArray fillStyleNames()
{
    return {"Auto", "Minimal", "Standard", "Busy"};
}

juce::StringArray drumGrooveNames()
{
    return {"Swing", "Jazz Brushes", "Bossa",  "Samba", "Funk",          "Pop",         "Rock",
            "Half-Time", "Shuffle", "Ballad", "Lo-Fi", "Ambient Pulse", "Follow Style"};
}

juce::StringArray programNames(PartId partId)
{
    juce::StringArray names{"None"};
    if (partId == PartId::Drums)
    {
        for (const auto name : GeneralMidi::drumKitNames())
            names.add(juce::String(name.data(), name.size()));
        return names;
    }
    for (const auto name : GeneralMidi::programNames())
        names.add(juce::String(name.data(), name.size()));
    return names;
}

juce::StringArray instrumentNames()
{
    juce::StringArray names;
    for (const auto name : kInstrumentNames)
        names.add(juce::String(name.data(), name.size()));
    return names;
}

juce::StringArray interactionNames()
{
    return {"Off", "Listen", "Call & Response", "Trade", "Harmony"};
}

juce::StringArray leadChannelNames()
{
    juce::StringArray names{"Any"};
    for (int channel = 1; channel <= kMidiChannelCount; ++channel)
        names.add(juce::String(channel));
    return names;
}

juce::StringArray meterNames()
{
    return {"2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "9/8", "12/8"};
}

juce::StringArray songRootNames()
{
    return {"A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#"};
}

juce::StringArray songFormNames()
{
    return {"Verse-Chorus", "Verse-Chorus-Bridge", "AABA", "Twelve Bar Blues", "Custom"};
}

juce::StringArray introOutroBarNames()
{
    return {"0", "2", "4", "8", "16"};
}

juce::StringArray mainSectionBarNames()
{
    return {"4", "8", "12", "16", "24", "32"};
}

juce::StringArray shortSectionBarNames()
{
    return {"4", "8", "16"};
}

const char* partPrefix(PartId partId) noexcept
{
    switch (partId)
    {
    case PartId::Voices:
        return "voices";
    case PartId::Arp:
        return "arp";
    case PartId::Improv:
        return "improv";
    case PartId::Bass:
        return "bass";
    case PartId::Comp:
        return "comp";
    case PartId::Drums:
        break;
    }
    return "drums";
}

const char* partTitle(PartId partId) noexcept
{
    switch (partId)
    {
    case PartId::Voices:
        return "Voices";
    case PartId::Arp:
        return "Arp";
    case PartId::Improv:
        return "Improv";
    case PartId::Bass:
        return "Bass";
    case PartId::Comp:
        return "Comp";
    case PartId::Drums:
        break;
    }
    return "Drums";
}

const char* enabledTitle(PartId partId) noexcept
{
    switch (partId)
    {
    case PartId::Bass:
        return "Bass";
    case PartId::Comp:
        return "Comping";
    case PartId::Voices:
    case PartId::Arp:
    case PartId::Improv:
    case PartId::Drums:
        break;
    }
    return "Drums";
}

const char* fieldSuffix(PartField field) noexcept
{
    switch (field)
    {
    case PartField::Enabled:
        return "On";
    case PartField::Mute:
        return "Mute";
    case PartField::Solo:
        return "Solo";
    case PartField::Channel:
        return "Channel";
    case PartField::Transpose:
        return "Transpose";
    case PartField::Velocity:
        return "VelocityScale";
    case PartField::Program:
        return "Program";
    case PartField::BankMsb:
        return "BankMsb";
    case PartField::BankLsb:
        return "BankLsb";
    case PartField::Volume:
        return "Volume";
    case PartField::Pan:
        return "Pan";
    case PartField::Instrument:
        return "Instrument";
    case PartField::Level:
        return "Level";
    case PartField::PanInternal:
        return "PanInternal";
    case PartField::Reverb:
        return "Reverb";
    case PartField::Delay:
        break;
    }
    return "Delay";
}

ParameterSpec toggle(const juce::String& id, const juce::String& name, bool defaultValue,
                     int version = ParameterIds::kVersion)
{
    return {id, name, ParameterKind::Toggle, version, 0.0f, 1.0f, defaultValue ? 1.0f : 0.0f, 1.0f, kLinearSkew,
            kWholeDecimals, kNoLabel, {}};
}

ParameterSpec integer(const juce::String& id, const juce::String& name, int minimum, int maximum, int defaultValue,
                      int version = ParameterIds::kVersion)
{
    return {id,
            name,
            ParameterKind::Integer,
            version,
            static_cast<float>(minimum),
            static_cast<float>(maximum),
            static_cast<float>(defaultValue),
            1.0f,
            kLinearSkew,
            kWholeDecimals,
            kNoLabel,
            {}};
}

ParameterSpec choice(const juce::String& id, const juce::String& name, const juce::StringArray& choices,
                     int defaultIndex, int version = ParameterIds::kVersion)
{
    return {id,
            name,
            ParameterKind::Choice,
            version,
            0.0f,
            static_cast<float>(choices.size() - 1),
            static_cast<float>(defaultIndex),
            1.0f,
            kLinearSkew,
            kWholeDecimals,
            kNoLabel,
            choices};
}

ParameterSpec number(const juce::String& id, const juce::String& name, float minimum, float maximum,
                     float defaultValue, float interval, float skew, int decimals, const juce::String& label,
                     int version = ParameterIds::kVersion)
{
    return {id, name, ParameterKind::Number, version, minimum, maximum, defaultValue, interval, skew, decimals, label,
            {}};
}

ParameterSpec percent(const juce::String& id, const juce::String& name, float minimum, float maximum,
                      float defaultValue, int version = ParameterIds::kVersion)
{
    return number(id, name, minimum, maximum, defaultValue, kContinuous, kLinearSkew, kWholeDecimals, kPercentLabel,
                  version);
}

void addPartParameters(std::vector<ParameterSpec>& table, PartId partId)
{
    const juce::String title = partTitle(partId);
    const auto id = [&](PartField field) { return ParameterIds::part(partId, field); };

    if (partId == PartId::Bass || partId == PartId::Comp || partId == PartId::Drums)
        table.push_back(toggle(id(PartField::Enabled), enabledTitle(partId), false, ParameterIds::kVersionTwo));

    table.push_back(toggle(id(PartField::Mute), title + " Mute", false, ParameterIds::kVersionTwo));
    table.push_back(toggle(id(PartField::Solo), title + " Solo", false, ParameterIds::kVersionTwo));
    table.push_back(integer(id(PartField::Channel), title + " Channel", kMinimumPartChannel, kMaximumPartChannel,
                            kDefaultPartChannels[indexOf(partId)], ParameterIds::kVersionTwo));
    table.push_back(integer(id(PartField::Transpose), title + " Transpose", -kMaximumTranspose, kMaximumTranspose, 0,
                            ParameterIds::kVersionTwo));
    table.push_back(percent(id(PartField::Velocity), title + " Velocity Scale", kMinimumVelocityScalePercent,
                            kMaximumVelocityScalePercent, kDefaultVelocityScalePercent, ParameterIds::kVersionTwo));
    table.push_back(choice(id(PartField::Program), title + " Program", programNames(partId), 0,
                           ParameterIds::kVersionTwo));
    table.push_back(integer(id(PartField::BankMsb), title + " Bank MSB", 0, kMaximumMidiData, 0,
                            ParameterIds::kVersionTwo));
    table.push_back(integer(id(PartField::BankLsb), title + " Bank LSB", 0, kMaximumMidiData, 0,
                            ParameterIds::kVersionTwo));
    table.push_back(integer(id(PartField::Volume), title + " MIDI Volume", 0, kMaximumMidiData, kDefaultMidiVolume,
                            ParameterIds::kVersionTwo));
    table.push_back(integer(id(PartField::Pan), title + " MIDI Pan", kMinimumMidiPan, kMaximumMidiPan, 0,
                            ParameterIds::kVersionTwo));
    table.push_back(choice(id(PartField::Instrument), title + " Instrument", instrumentNames(),
                           static_cast<int>(kDefaultInstruments[indexOf(partId)]), ParameterIds::kVersionTwo));
    table.push_back(number(id(PartField::Level), title + " Level", kMinimumLevelDb, kMaximumLevelDb, 0.0f,
                           kLevelStepDb, kLinearSkew, kTenthDecimals, kDecibelLabel, ParameterIds::kVersionTwo));
    table.push_back(percent(id(PartField::PanInternal), title + " Pan", -kInternalPanLimit, kInternalPanLimit, 0.0f,
                            ParameterIds::kVersionTwo));
    table.push_back(percent(id(PartField::Reverb), title + " Reverb", kNoPercent, kFullPercent, kDefaultReverbPercent,
                            ParameterIds::kVersionTwo));
    table.push_back(percent(id(PartField::Delay), title + " Delay", kNoPercent, kFullPercent, kNoPercent,
                            ParameterIds::kVersionTwo));
}

void addDrumFeelParameters(std::vector<ParameterSpec>& table)
{
    namespace Ids = ParameterIds;
    constexpr int version = Ids::kVersionTwo;
    table.push_back(percent(Ids::drumVariation, "Variation", kNoPercent, kFullPercent,
                            DrumSettings::kDefaultVariation * kFullPercent, version));
    table.push_back(number(Ids::drumFeel, "Feel", -kMaximumFeelMs, kMaximumFeelMs, 0.0f, 1.0f, kLinearSkew,
                           kWholeDecimals, kMillisecondsLabel, version));
    table.push_back(percent(Ids::drumHumanize, "Humanize", kNoPercent, kFullPercent,
                            DrumSettings::kDefaultHumanize * kFullPercent, version));
    table.push_back(toggle(Ids::drumSongAware, "Song Aware", true, version));
    table.push_back(percent(Ids::drumLockBass, "Lock To Bass", kNoPercent, kFullPercent,
                            DrumSettings::kDefaultLockBass * kFullPercent, version));
    table.push_back(percent(Ids::drumGhost, "Ghost Notes", kNoPercent, kFullPercent,
                            DrumSettings::kDefaultGhost * kFullPercent, version));
    table.push_back(percent(Ids::drumHiHatOpen, "Open Hat", kNoPercent, kFullPercent,
                            DrumSettings::kDefaultOpenHat * kFullPercent, version));
    table.push_back(choice(Ids::drumFillStyle, "Fill Style", fillStyleNames(), 0, version));
}

void addSongParameters(std::vector<ParameterSpec>& table)
{
    namespace Ids = ParameterIds;
    constexpr int version = Ids::kVersionTwo;
    table.push_back(toggle(Ids::songOn, "Song Mode", false, version));
    table.push_back(choice(Ids::songSource, "Song Source", {"Style Template", "My Progression"}, 0, version));
    table.push_back(choice(Ids::songStyle, "Song Style", improvStyleNames(), kPopStyle, version));
    table.push_back(choice(Ids::songRoot, "Base Note", songRootNames(), kRootChoiceOfC, version));
    table.push_back(choice(Ids::songMode, "Mode", {"Major", "Minor", "Dorian", "Mixolydian"}, 0, version));
    table.push_back(choice(Ids::songForm, "Form", songFormNames(), kVerseChorusBridgeForm, version));
    table.push_back(choice(Ids::songLengthUnit, "Length Unit", {"Time", "Bars"}, 0, version));
    table.push_back(integer(Ids::songSeconds, "Length", SongSettings::kMinimumSeconds, SongSettings::kMaximumSeconds,
                            kDefaultSongSeconds, version));
    table.push_back(integer(Ids::songBarsTarget, "Length (bars)", SongSettings::kMinimumBarsTarget,
                            SongSettings::kMaximumBarsTarget, kDefaultSongBarsTarget, version));
    table.push_back(toggle(Ids::songFit, "Fit Duration", true, version));
    table.push_back(choice(Ids::songIntroBars, "Intro Bars", introOutroBarNames(), kFourBarsOfIntroOrOutro, version));
    table.push_back(integer(Ids::songVerses, "Verses", 0, SongSettings::kMaximumVerses, kDefaultSongVerses, version));
    table.push_back(choice(Ids::songVerseBars, "Verse Bars", mainSectionBarNames(), kEightBarsOfSection, version));
    table.push_back(toggle(Ids::songPreChorus, "Pre-Chorus", false, version));
    table.push_back(choice(Ids::songPreChorusBars, "Pre-Chorus Bars", {"2", "4", "8"}, kFourBarsOfPreChorus, version));
    table.push_back(integer(Ids::songChoruses, "Choruses", 0, SongSettings::kMaximumChoruses, kDefaultSongChoruses,
                            version));
    table.push_back(choice(Ids::songChorusBars, "Chorus Bars", mainSectionBarNames(), kEightBarsOfSection, version));
    table.push_back(integer(Ids::songBridges, "Bridge", 0, SongSettings::kMaximumBridges, kDefaultSongBridges, version));
    table.push_back(choice(Ids::songBridgeBars, "Bridge Bars", shortSectionBarNames(), kEightBarsOfSection, version));
    table.push_back(integer(Ids::songSolos, "Solos", 0, SongSettings::kMaximumSolos, kDefaultSongSolos, version));
    table.push_back(choice(Ids::songSoloBars, "Solo Bars", {"4", "8", "16", "32"}, kEightBarsOfSection, version));
    table.push_back(toggle(Ids::songBreakdown, "Breakdown", false, version));
    table.push_back(choice(Ids::songBreakdownBars, "Breakdown Bars", shortSectionBarNames(), kEightBarsOfSection,
                           version));
    table.push_back(choice(Ids::songOutroBars, "Outro Bars", introOutroBarNames(), kFourBarsOfIntroOrOutro, version));
    table.push_back(choice(Ids::songEnd, "At The End", {"Stop", "Loop", "Hold Last Chord"}, 0, version));
    table.push_back(number(Ids::songSeed, "Song Seed", 0.0f, static_cast<float>(SongSettings::kMaximumSeed),
                           static_cast<float>(kDefaultSongSeed), kWholeStep, kLinearSkew, kWholeDecimals, kNoLabel,
                           version));
    table.push_back(toggle(Ids::songSeedLock, "Lock Seed", true, version));
}

std::unique_ptr<juce::RangedAudioParameter> parameterFor(const ParameterSpec& spec)
{
    const juce::ParameterID identifier{spec.id, spec.version};
    switch (spec.kind)
    {
    case ParameterKind::Toggle:
        return std::make_unique<juce::AudioParameterBool>(identifier, spec.name, spec.defaultValue >= 0.5f);
    case ParameterKind::Integer:
        return std::make_unique<juce::AudioParameterInt>(identifier, spec.name, static_cast<int>(spec.minimum),
                                                         static_cast<int>(spec.maximum),
                                                         static_cast<int>(spec.defaultValue));
    case ParameterKind::Choice:
        return std::make_unique<juce::AudioParameterChoice>(identifier, spec.name, spec.choices,
                                                            static_cast<int>(spec.defaultValue));
    case ParameterKind::Number:
        break;
    }

    const int decimals = spec.decimals;
    const auto format = [decimals](float value, int) { return juce::String(value, decimals); };
    const juce::NormalisableRange<float> range{spec.minimum, spec.maximum, spec.interval, spec.skew};
    return std::make_unique<juce::AudioParameterFloat>(
        identifier, spec.name, range, spec.defaultValue,
        juce::AudioParameterFloatAttributes().withLabel(spec.label).withStringFromValueFunction(format));
}
}

juce::String ParameterIds::voiceStyle(int voiceIndex)
{
    return "voice" + juce::String(voiceIndex + 1) + "Style";
}

juce::String ParameterIds::part(PartId partId, PartField field)
{
    return juce::String(partPrefix(partId)) + fieldSuffix(field);
}

std::vector<ParameterSpec> parameterTable(bool synthOnByDefault, bool hostSyncByDefault)
{
    namespace Ids = ParameterIds;
    std::vector<ParameterSpec> table;

    table.push_back(toggle(Ids::play, "Play", false));
    table.push_back(toggle(Ids::hostSync, "Host Sync", hostSyncByDefault));
    table.push_back(number(Ids::bpm, "Tempo", kMinimumBpm, kMaximumBpm, kDefaultBpm, kBpmStep, kLinearSkew,
                           kTenthDecimals, kBpmLabel));
    table.push_back(choice(Ids::chordSource, "Chord Source", {"Progression", "Live MIDI"}, kProgressionSource));
    table.push_back(choice(Ids::liveQuantize, "Live Quantize", {"Off", "1/4", "1/2", "1 Bar"}, kQuarterQuantize));

    table.push_back(integer(Ids::voiceCount, "Voices", kMinVoices, kMaxVoices, kDefaultVoiceCount));
    table.push_back(integer(Ids::lowNote, "Low Note", kLowNoteMinimum, kLowNoteMaximum, kDefaultLowNote));
    table.push_back(integer(Ids::highNote, "High Note", kHighNoteMinimum, kHighNoteMaximum, kDefaultHighNote));
    table.push_back(choice(Ids::leadingMode, "Voice Leading", {"Proximity", "Resolution Rules", "Probabilistic"},
                           kResolutionRulesMode));
    table.push_back(number(Ids::temperature, "Temperature", kMinimumTemperature, kMaximumTemperature, kDefaultTemperature,
                           kContinuous, kTemperatureSkew, kHundredthDecimals, kNoLabel));
    table.push_back(number(Ids::pathSpan, "Path Span", kMinimumPathSpan, kMaximumPathSpan, kDefaultPathSpan,
                           kContinuous, kLinearSkew, kThousandthDecimals, kNoLabel));
    table.push_back(choice(Ids::pathRate, "Path Rate", gridRateNames(), kSixteenthRate));

    for (int voice = 0; voice < kMaxVoices; ++voice)
        table.push_back(choice(Ids::voiceStyle(voice), "Voice " + juce::String(voice + 1) + " Path", pathStyleNames(),
                               kAutoStyle));

    table.push_back(toggle(Ids::voicesOn, "Sustain Voices", true));
    table.push_back(toggle(Ids::arpOn, "Arpeggiator", true));
    table.push_back(choice(Ids::arpMode, "Arp Mode", arpModeNames(), kUpMode));
    table.push_back(choice(Ids::arpRate, "Arp Rate", gridRateNames(), kEighthRate));
    table.push_back(integer(Ids::arpOctaves, "Octaves", kMinimumOctaves, kMaximumOctaves, kDefaultOctaves));
    table.push_back(percent(Ids::arpGate, "Gate", kMinimumGatePercent, kFullPercent, kDefaultGatePercent));
    table.push_back(integer(Ids::arpRatchet, "Ratchet", kMinimumRatchet, kMaximumRatchet, kDefaultRatchet));
    table.push_back(choice(Ids::arpVelocity, "Velocity Pattern", velocityPatternNames(), kAccent4Pattern));
    table.push_back(percent(Ids::swing, "Swing", kNoPercent, kMaximumSwingPercent, kDefaultSwingPercent));

    table.push_back(toggle(Ids::improvOn, "Improviser", false));
    table.push_back(choice(Ids::improvRate, "Improv Rate", gridRateNames(), kSixteenthRate));
    table.push_back(percent(Ids::density, "Density", kNoPercent, kFullPercent, kDefaultDensityPercent));
    table.push_back(percent(Ids::tension, "Tension", kNoPercent, kFullPercent, kDefaultTensionPercent));
    table.push_back(percent(Ids::chromatic, "Chromaticism", kNoPercent, kFullPercent, kDefaultChromaticPercent));
    table.push_back(toggle(Ids::approach, "Target Next Chord", true));
    table.push_back(integer(Ids::phraseBars, "Phrase Length", kMinimumPhraseBars, kMaximumPhraseBars,
                            kDefaultPhraseBars));
    table.push_back(percent(Ids::rest, "Rest", kNoPercent, kMaximumRestPercent, kDefaultRestPercent));
    table.push_back(integer(Ids::improvLow, "Improv Low", kImprovLowMinimum, kImprovLowMaximum, kImprovLowDefault));
    table.push_back(integer(Ids::improvHigh, "Improv High", kImprovHighMinimum, kImprovHighMaximum,
                            kImprovHighDefault));
    table.push_back(integer(Ids::seed, "Seed", kMinimumSeed, kMaximumSeed, kDefaultSeed));
    table.push_back(toggle(Ids::seedLock, "Lock Seed", true));

    table.push_back(choice(Ids::routing, "MIDI Routing", {"By Part", "By Voice", "Single Channel", "Custom"}, kByPartRouting));
    table.push_back(choice(Ids::outputPart, "Output Parts", {"All", "Voices", "Arp", "Improv"}, kAllParts));
    table.push_back(toggle(Ids::synthOn, "Internal Sound", synthOnByDefault));
    table.push_back(percent(Ids::synthTone, "Brightness", kNoPercent, kFullPercent, kDefaultTonePercent));
    table.push_back(number(Ids::volume, "Volume", kMinimumVolumeDb, kMaximumVolumeDb, kDefaultVolumeDb, kContinuous,
                           kLinearSkew, kTenthDecimals, kDecibelLabel));

    table.push_back(choice(Ids::meter, "Meter", meterNames(), kFourFourMeter, Ids::kVersionTwo));
    table.push_back(percent(Ids::improvSyncopation, "Syncopation", kNoPercent, kFullPercent,
                            kDefaultSyncopationPercent, Ids::kVersionTwo));
    table.push_back(percent(Ids::improvRhythmVariety, "Rhythm Variety", kNoPercent, kFullPercent,
                            kDefaultRhythmVarietyPercent, Ids::kVersionTwo));
    table.push_back(percent(Ids::improvCreativity, "Creativity", kNoPercent, kFullPercent, kDefaultCreativityPercent,
                            Ids::kVersionTwo));
    table.push_back(percent(Ids::improvLeaps, "Leaps", kNoPercent, kFullPercent, kDefaultLeapsPercent, Ids::kVersionTwo));
    table.push_back(percent(Ids::improvMotif, "Motif", kNoPercent, kFullPercent, kDefaultMotifPercent, Ids::kVersionTwo));
    table.push_back(choice(Ids::improvStyle, "Improv Style", improvStyleNames(), 0, Ids::kVersionTwo));
    table.push_back(choice(Ids::improvSafety, "Safety", improvSafetyNames(), 0, Ids::kVersionTwo));
    table.push_back(choice(Ids::improvArticulation, "Articulation", {"Staccato", "Normal", "Legato"},
                           kNormalArticulation, Ids::kVersionTwo));
    table.push_back(number(Ids::improvFeel, "Feel", -kFeelLimitMilliseconds, kFeelLimitMilliseconds, 0.0f, kContinuous,
                           kLinearSkew, kTenthDecimals, kMillisecondLabel, Ids::kVersionTwo));
    table.push_back(percent(Ids::improvHumanize, "Humanize", kNoPercent, kFullPercent, kDefaultHumanizePercent,
                            Ids::kVersionTwo));
    table.push_back(toggle(Ids::improvExpression, "Expression", false, Ids::kVersionTwo));
    table.push_back(percent(Ids::improvIntensity, "Intensity", kNoPercent, kFullPercent, kDefaultIntensityPercent,
                            Ids::kVersionTwo));
    table.push_back(toggle(Ids::improvBuild, "Solo Build", false, Ids::kVersionTwo));
    table.push_back(integer(Ids::improvBuildBars, "Build Bars", kMinimumBuildBars, kMaximumBuildBars, kDefaultBuildBars,
                            Ids::kVersionTwo));
    table.push_back(choice(Ids::improvInteraction, "Interaction", interactionNames(), 0, Ids::kVersionTwo));
    table.push_back(choice(Ids::tradeBars, "Trade Bars", {"2", "4", "8"}, kDefaultTradeBarsIndex, Ids::kVersionTwo));
    table.push_back(choice(Ids::harmonyInterval, "Harmony", {"Third", "Sixth"}, 0, Ids::kVersionTwo));
    table.push_back(choice(Ids::leadInputChannel, "Lead Channel", leadChannelNames(), 0, Ids::kVersionTwo));
    table.push_back(integer(Ids::splitNote, "Split Note", kLowestMidiNote, kHighestMidiNote, kDefaultSplitNote,
                            Ids::kVersionTwo));
    table.push_back(integer(Ids::pitchBendRange, "Bend Range", kMinimumBendRange, kMaximumBendRange, kDefaultBendRange,
                            Ids::kVersionTwo));
    table.push_back(choice(Ids::bassStyle, "Bass Style", bassStyleNames(), kFollowStyleBass, Ids::kVersionTwo));
    table.push_back(integer(Ids::bassLow, "Bass Low", kBassLowMinimum, kBassLowMaximum, BassSettings::kDefaultLow,
                            Ids::kVersionTwo));
    table.push_back(integer(Ids::bassHigh, "Bass High", kBassHighMinimum, kBassHighMaximum, BassSettings::kDefaultHigh,
                            Ids::kVersionTwo));
    table.push_back(choice(Ids::compVoicing, "Voicing", compVoicingNames(), kRootlessAVoicing, Ids::kVersionTwo));
    table.push_back(choice(Ids::compPattern, "Comp Pattern", compPatternNames(), kFollowStyleComp, Ids::kVersionTwo));
    table.push_back(integer(Ids::compLow, "Comp Low", kCompLowMinimum, kCompLowMaximum, CompSettings::kDefaultLow,
                            Ids::kVersionTwo));
    table.push_back(integer(Ids::compHigh, "Comp High", kCompHighMinimum, kCompHighMaximum, CompSettings::kDefaultHigh,
                            Ids::kVersionTwo));
    table.push_back(percent(Ids::compDensity, "Comp Density", kNoPercent, kFullPercent, kDefaultCompDensityPercent,
                            Ids::kVersionTwo));
    table.push_back(choice(Ids::drumGroove, "Groove", drumGrooveNames(), kFollowStyleGroove, Ids::kVersionTwo));
    table.push_back(choice(Ids::drumFillBars, "Fill Every", {"4 bars", "8 bars", "16 bars"}, kDefaultFillBarsIndex,
                           Ids::kVersionTwo));
    table.push_back(percent(Ids::drumComplexity, "Complexity", kNoPercent, kFullPercent, kDefaultComplexityPercent,
                            Ids::kVersionTwo));
    table.push_back(percent(Ids::reverbSize, "Reverb Size", kNoPercent, kFullPercent, kDefaultRoomPercent,
                            Ids::kVersionTwo));
    table.push_back(percent(Ids::reverbLevel, "Reverb Level", kNoPercent, kFullPercent, kDefaultReverbLevelPercent,
                            Ids::kVersionTwo));
    table.push_back(choice(Ids::delayTime, "Delay Time", {"1/8", "1/8D", "1/4"}, kDottedEighthDelay, Ids::kVersionTwo));
    table.push_back(percent(Ids::delayFeedback, "Delay Feedback", kNoPercent, kMaximumFeedbackPercent,
                            kDefaultFeedbackPercent, Ids::kVersionTwo));
    table.push_back(integer(Ids::exportChoruses, "Export Choruses", kMinimumChoruses, kMaximumChoruses,
                            kMinimumChoruses, Ids::kVersionTwo));
    for (int part = 0; part < kPartCount; ++part)
        addPartParameters(table, static_cast<PartId>(part));
    addSongParameters(table);
    addDrumFeelParameters(table);

    return table;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(bool synthOnByDefault,
                                                                          bool hostSyncByDefault)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const ParameterSpec& spec : parameterTable(synthOnByDefault, hostSyncByDefault))
        layout.add(parameterFor(spec));
    return layout;
}
}
