#include "Plugin/StateSerializer.h"

#include <cmath>

#include "Core/Theory/ChordParser.h"
#include "Core/Theory/ProgressionScript.h"
#include "Plugin/StateMigration.h"

namespace arpe
{
namespace
{
const juce::Identifier kProgressionType{"Progression"};
const juce::Identifier kTextProperty{"text"};
const juce::Identifier kUiType{"Ui"};
const juce::Identifier kScaleProperty{"scale"};
const juce::Identifier kPartsType{"Parts"};
const juce::Identifier kFormType{"Form"};
const juce::Identifier kMidiLearnType{"MidiLearn"};
const juce::Identifier kHostedInstrumentsType{"HostedInstruments"};
const juce::Identifier kFavoritesType{"Favorites"};
const juce::Identifier kSongType{"Song"};
const juce::Identifier kCategoryProperty{"category"};
const juce::Identifier kTagsProperty{"tags"};
const juce::Identifier kAuthorProperty{"author"};
const juce::Identifier kDescriptionProperty{"description"};
const juce::String kTagSeparator{","};

juce::ValueTree sectionOrEmpty(const juce::ValueTree& section, const juce::Identifier& type)
{
    return section.isValid() ? section.createCopy() : juce::ValueTree{type};
}

juce::ValueTree readSection(const juce::ValueTree& root, const juce::Identifier& type)
{
    return sectionOrEmpty(root.getChildWithName(type), type);
}

juce::ValueTree songSection(const juce::ValueTree& stored)
{
    auto song = sectionOrEmpty(stored, kSongType);
    if (!song.hasProperty(StateSerializer::songMatrixProperty))
        song.setProperty(StateSerializer::songMatrixProperty, juce::String{}, nullptr);
    if (!song.hasProperty(StateSerializer::songModulationProperty))
        song.setProperty(StateSerializer::songModulationProperty, false, nullptr);
    return song;
}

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
const juce::Identifier StateSerializer::songMatrixProperty{"matrix"};
const juce::Identifier StateSerializer::songModulationProperty{"modulation"};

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
    if (!isValidProgression(text))
        return {};
    return juce::String(ProgressionScript::format(ProgressionScript::parse(text.toStdString()).source));
}

juce::File StateSerializer::factoryPresetFolder()
{
    return juce::File::getSpecialLocation(juce::File::commonApplicationDataDirectory)
        .getChildFile(JucePlugin_Manufacturer)
        .getChildFile(JucePlugin_Name)
        .getChildFile("Factory Presets");
}

PresetMetadata StateSerializer::readMetadata(const juce::XmlElement& root)
{
    PresetMetadata metadata;
    metadata.category = root.getStringAttribute(kCategoryProperty);
    metadata.tags.addTokens(root.getStringAttribute(kTagsProperty), kTagSeparator, {});
    metadata.tags.trim();
    metadata.tags.removeEmptyStrings();
    metadata.author = root.getStringAttribute(kAuthorProperty);
    metadata.description = root.getStringAttribute(kDescriptionProperty);
    return metadata;
}

juce::ValueTree StateSerializer::toTree(const PluginState& state)
{
    juce::ValueTree root{StateMigration::rootType};
    root.setProperty(StateMigration::schemaProperty, juce::String(StateMigration::kCurrentSchema), nullptr);
    const auto& metadata = state.metadata;
    if (metadata.category.isNotEmpty())
        root.setProperty(kCategoryProperty, metadata.category, nullptr);
    if (!metadata.tags.isEmpty())
        root.setProperty(kTagsProperty, metadata.tags.joinIntoString(kTagSeparator), nullptr);
    if (metadata.author.isNotEmpty())
        root.setProperty(kAuthorProperty, metadata.author, nullptr);
    if (metadata.description.isNotEmpty())
        root.setProperty(kDescriptionProperty, metadata.description, nullptr);
    root.appendChild(state.parameters.createCopy(), nullptr);

    juce::ValueTree progression{kProgressionType};
    progression.setProperty(kTextProperty, state.progressionText, nullptr);
    root.appendChild(progression, nullptr);

    root.appendChild(sectionOrEmpty(state.sections.parts, kPartsType), nullptr);
    root.appendChild(sectionOrEmpty(state.sections.form, kFormType), nullptr);
    root.appendChild(sectionOrEmpty(state.sections.midiLearn, kMidiLearnType), nullptr);
    root.appendChild(sectionOrEmpty(state.sections.hostedInstruments, kHostedInstrumentsType), nullptr);
    root.appendChild(sectionOrEmpty(state.sections.favorites, kFavoritesType), nullptr);
    root.appendChild(songSection(state.sections.song), nullptr);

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
    auto root = juce::ValueTree::fromXml(xml);
    const auto schema = StateMigration::schemaOf(root);
    if (!schema.has_value() || *schema < StateMigration::kFirstSchema || *schema > StateMigration::kCurrentSchema)
        return std::nullopt;

    root = StateMigration::toCurrentSchema(root, *schema, parameterType);

    const auto parameters = root.getChildWithName(parameterType);
    const auto progression = root.getChildWithName(kProgressionType);
    if (!parameters.isValid() || !progression.isValid() || !progression.hasProperty(kTextProperty))
        return std::nullopt;

    const auto text = progression.getProperty(kTextProperty).toString();
    if (!isValidProgression(text))
        return std::nullopt;

    auto completed = parameters.createCopy();
    StateMigration::removeInvalidParameters(completed);
    StateMigration::fillMissingParameters(completed);
    const StateSections sections{readSection(root, kPartsType),     readSection(root, kFormType),
                                 readSection(root, kMidiLearnType), readSection(root, kHostedInstrumentsType),
                                 readSection(root, kFavoritesType), songSection(root.getChildWithName(kSongType))};
    return PluginState{completed, canonicalProgression(text), readScale(root.getChildWithName(kUiType)), sections,
                       readMetadata(xml)};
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
