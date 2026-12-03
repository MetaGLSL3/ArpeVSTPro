#pragma once

#include <cstdint>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Core/Constants.h"

namespace arpe
{
enum class MidiRouting : std::uint8_t
{
    ByPart,
    ByVoice,
    SingleChannel
};

enum class OutputPart : std::uint8_t
{
    All,
    Voices,
    Arpeggio,
    Improvisation
};

namespace ParameterIds
{
inline constexpr int kVersion = 1;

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

juce::String voiceStyle(int voiceIndex);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(bool synthOnByDefault,
                                                                          bool hostSyncByDefault);
}
