#include "Plugin/StateSerializer.h"

#include <cmath>

#include "Core/Theory/ChordParser.h"

namespace arpe
{
namespace
{
const juce::Identifier kRootType{"ArpeVSTProState"};
const juce::Identifier kSchemaProperty{"schema"};
const juce::Identifier kProgressionType{"Progression"};
const juce::Identifier kTextProperty{"text"};
const juce::Identifier kUiType{"Ui"};
const juce::Identifier kScaleProperty{"scale"};
const juce::String kSchemaVersion{"1"};

std::optional<float> readScale(const juce::ValueTree& ui)
{
    if (!ui.isValid() || !ui.hasProperty(kScaleProperty))
        return std::nullopt;

    const auto scale = static_cast<float>(static_cast<double>(ui.getProperty(kScaleProperty)));
    if (!std::isfinite(scale) || scale < StateSerializer::kMinimumUiScale || scale > StateSerializer::kMaximumUiScale)
        return std::nullopt;
    return scale;
}
}

const juce::String StateSerializer::presetExtension{".arpepreset"};

juce::File StateSerializer::presetFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile(JucePlugin_Name)
        .getChildFile("Presets");
}

bool StateSerializer::isValidProgression(const juce::String& text)
{
    return !ChordParser::parseProgression(text.toStdString()).error.has_value();
}

juce::String StateSerializer::canonicalProgression(const juce::String& text)
{
    const auto parsed = ChordParser::parseProgression(text.toStdString());
    if (parsed.error.has_value())
        return {};
    return juce::String(ChordParser::formatProgression(parsed.progression));
}

juce::ValueTree StateSerializer::toTree(const PluginState& state)
{
    juce::ValueTree root{kRootType};
    root.setProperty(kSchemaProperty, kSchemaVersion, nullptr);
    root.appendChild(state.parameters.createCopy(), nullptr);

    juce::ValueTree progression{kProgressionType};
    progression.setProperty(kTextProperty, state.progressionText, nullptr);
    root.appendChild(progression, nullptr);

    if (state.uiScale.has_value())
    {
        juce::ValueTree ui{kUiType};
        ui.setProperty(kScaleProperty, static_cast<double>(*state.uiScale), nullptr);
        root.appendChild(ui, nullptr);
    }

    return root;
}

std::optional<PluginState> StateSerializer::fromXml(const juce::XmlElement& xml, const juce::Identifier& parameterType)
{
    const auto root = juce::ValueTree::fromXml(xml);
    if (!root.hasType(kRootType) || root.getProperty(kSchemaProperty).toString() != kSchemaVersion)
        return std::nullopt;

    const auto parameters = root.getChildWithName(parameterType);
    const auto progression = root.getChildWithName(kProgressionType);
    if (!parameters.isValid() || !progression.isValid() || !progression.hasProperty(kTextProperty))
        return std::nullopt;

    const auto text = progression.getProperty(kTextProperty).toString();
    if (!isValidProgression(text))
        return std::nullopt;

    return PluginState{parameters.createCopy(), canonicalProgression(text), readScale(root.getChildWithName(kUiType))};
}

void StateSerializer::writeBinary(const PluginState& state, juce::MemoryBlock& destination)
{
    if (const auto xml = toTree(state).createXml())
        juce::AudioProcessor::copyXmlToBinary(*xml, destination);
}

std::optional<PluginState> StateSerializer::readBinary(const void* data, int sizeInBytes,
                                                       const juce::Identifier& parameterType)
{
    if (data == nullptr || sizeInBytes <= 0)
        return std::nullopt;

    const auto xml = juce::AudioProcessor::getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr)
        return std::nullopt;
    return fromXml(*xml, parameterType);
}

bool StateSerializer::writePreset(const PluginState& state, const juce::File& file)
{
    PluginState preset = state;
    preset.uiScale.reset();
    const auto xml = toTree(preset).createXml();
    return xml != nullptr && xml->writeTo(file);
}

std::optional<PluginState> StateSerializer::readPreset(const juce::File& file, const juce::Identifier& parameterType)
{
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr)
        return std::nullopt;

    auto state = fromXml(*xml, parameterType);
    if (state.has_value())
        state->uiScale.reset();
    return state;
}
}
