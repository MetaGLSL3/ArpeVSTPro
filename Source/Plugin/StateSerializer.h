#pragma once

#include <array>
#include <optional>

#include <juce_audio_processors/juce_audio_processors.h>

namespace arpe
{
struct FactoryProgression
{
    const char* name;
    const char* text;
};

inline constexpr std::array<FactoryProgression, 18> kFactoryProgressions{{
    {"ii-V-I turnaround", "Dm7 G7 Cmaj7 A7b9"},
    {"Minor fifths cycle", "Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8"},
    {"Minor four chords", "Am F C G"},
    {"Lydian descent", "Fmaj7#11 Em7 Dm7 Cmaj7"},
    {"Major ii-V-I cycle", "Dm7 G7 Cmaj7:8 Cm7 F7 Bbmaj7:8 Bbm7 Eb7 Abmaj7:8 Am7 D7 Gmaj7:8"},
    {"Minor ii-V-i cycle", "Dm7b5 G7b9 Cm6:8 Gm7b5 C7b9 Fm6:8 Cm7b5 F7b9 Bbm6:8 Am7b5 D7b9 Gm6:8"},
    {"12-bar blues", "F7 Bb7 F7 F7 Bb7 Bb7 F7 D7 Gm7 C7 F7 C7"},
    {"Minor blues", "Cm7 Cm7 Cm7 Cm7 Fm7 Fm7 Cm7 Cm7 Ab7 G7 Cm7 G7"},
    {"Rhythm-changes-like cycle",
     "Bbmaj7:2 G7:2 Cm7:2 F7:2 Dm7:2 G7:2 Cm7:2 F7:2 Fm7:2 Bb7:2 Ebmaj7:2 Ab7:2 Dm7:2 G7:2 Cm7:2 F7:2"},
    {"Modal vamp", "Dm7:16 Ebmaj7:8 Dm7:8"},
    {"Pop I-V-vi-IV", "C G Am F"},
    {"Three-tonic cycle", "Bmaj7:2 D7:2 Gmaj7:2 Bb7:2 Ebmaj7:4 Am7:2 D7:2 Gmaj7:2 Bb7:2 Ebmaj7:2 F#7:2 Bmaj7:4"},
    {"Ballad with secondary dominants", "Ebmaj7 C7 Fm7 Bb7 Gm7 C7 Fm7 Bb7 Ebmaj7 Eb7 Abmaj7 Db7 Gm7 C7 Fm7 Bb7"},
    {"Bossa", "Fmaj7:8 G7:8 Gm7 C7 Fmaj7:8 Bbmaj7:8 Eb7:8 Am7 D7 Gm7 C7"},
    {"Gospel turnaround", "C E7 Am C7 F Fdim7 C/G A7 Dm7 G7 C:8"},
    {"Modulating cinematic", "Dm Bb F C Fm Db Ab Eb Abm E B F#"},
    {"Andalusian cadence", "Am G F E7"},
    {"Ground bass", "D A Bm F#m G D G A"},
}};

struct StateSections
{
    juce::ValueTree parts;
    juce::ValueTree form;
    juce::ValueTree midiLearn;
    juce::ValueTree hostedInstruments;
    juce::ValueTree favorites;
    juce::ValueTree song;
};

struct PresetMetadata
{
    juce::String category;
    juce::StringArray tags;
    juce::String author;
    juce::String description;
};

struct PluginState
{
    juce::ValueTree parameters;
    juce::String progressionText;
    std::optional<float> uiScale;
    StateSections sections;
    PresetMetadata metadata;
};

class StateSerializer
{
public:
    static constexpr float kMinimumUiScale = 0.5f;
    static constexpr float kMaximumUiScale = 3.0f;
    static const juce::String presetExtension;
    static const juce::Identifier songMatrixProperty;
    static const juce::Identifier songModulationProperty;

    static juce::ValueTree toTree(const PluginState& state);
    static std::optional<PluginState> fromXml(const juce::XmlElement& xml, const juce::Identifier& parameterType);

    static void writeBinary(const PluginState& state, juce::MemoryBlock& destination);
    static std::optional<PluginState> readBinary(const void* data, int sizeInBytes,
                                                 const juce::Identifier& parameterType);

    static bool writePreset(const PluginState& state, const juce::File& file);
    static std::optional<PluginState> readPreset(const juce::File& file, const juce::Identifier& parameterType);

    static juce::File presetFolder();
    static juce::File factoryPresetFolder();
    static PresetMetadata readMetadata(const juce::XmlElement& root);
    static bool isValidProgression(const juce::String& text);
    static juce::String canonicalProgression(const juce::String& text);
};
}
