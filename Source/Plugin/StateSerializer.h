#pragma once

#include <array>
#include <optional>

#include <juce_audio_processors/juce_audio_processors.h>

namespace arpe
{
inline constexpr std::array<const char*, 4> kFactoryProgressions{
    "Dm7 G7 Cmaj7 A7b9",
    "Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8",
    "Am F C G",
    "Fmaj7#11 Em7 Dm7 Cmaj7",
};

struct StateSections
{
    juce::ValueTree parts;
    juce::ValueTree form;
    juce::ValueTree midiLearn;
    juce::ValueTree hostedInstruments;
    juce::ValueTree favorites;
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
