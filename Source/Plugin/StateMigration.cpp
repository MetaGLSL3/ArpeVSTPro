#include "Plugin/StateMigration.h"

#include <cmath>
#include <set>

#include "Core/Improv/ImprovTypes.h"
#include "Plugin/Parameters.h"
#include "Plugin/Sound/InstrumentId.h"

namespace arpe
{
namespace
{
const juce::Identifier kParameterNodeType{"PARAM"};
const juce::Identifier kParameterIdProperty{"id"};
const juce::Identifier kParameterValueProperty{"value"};
constexpr bool kDefaultSynthOn = true;
constexpr bool kDefaultHostSync = true;
constexpr int kMaximumSchemaDigits = 6;
const juce::String kDigits{"0123456789"};
const juce::String kNumberCharacters{"0123456789+-.eE"};
const juce::String kSongPrefix{"song"};

bool isFiniteNumber(const juce::var& value)
{
    const auto text = value.toString().trim();
    return text.isNotEmpty() && text.containsOnly(kNumberCharacters) && std::isfinite(text.getDoubleValue());
}

void useFreeSafety(juce::ValueTree& parameters)
{
    parameters.removeChild(parameters.getChildWithProperty(kParameterIdProperty, ParameterIds::improvSafety), nullptr);
    juce::ValueTree node{kParameterNodeType};
    node.setProperty(kParameterIdProperty, ParameterIds::improvSafety, nullptr);
    node.setProperty(kParameterValueProperty, static_cast<double>(ImprovSafety::Free), nullptr);
    parameters.appendChild(node, nullptr);
}

void useClassicPreview(juce::ValueTree& parameters)
{
    for (int part = 0; part < kPartCount; ++part)
    {
        juce::ValueTree node{kParameterNodeType};
        node.setProperty(kParameterIdProperty, ParameterIds::part(static_cast<PartId>(part), PartField::Instrument),
                         nullptr);
        node.setProperty(kParameterValueProperty, static_cast<double>(InstrumentId::ClassicPreview), nullptr);
        parameters.appendChild(node, nullptr);
    }
}

void resetSongParameters(juce::ValueTree& parameters)
{
    for (int index = parameters.getNumChildren() - 1; index >= 0; --index)
        if (parameters.getChild(index).getProperty(kParameterIdProperty).toString().startsWith(kSongPrefix))
            parameters.removeChild(index, nullptr);
}
}

const juce::Identifier StateMigration::rootType{"ArpeVSTProState"};
const juce::Identifier StateMigration::schemaProperty{"schema"};

std::optional<int> StateMigration::schemaOf(const juce::ValueTree& root)
{
    if (!root.hasType(rootType))
        return std::nullopt;

    const auto text = root.getProperty(schemaProperty).toString();
    if (text.isEmpty() || !text.containsOnly(kDigits) || text.length() > kMaximumSchemaDigits)
        return std::nullopt;
    return text.getIntValue();
}

void StateMigration::removeInvalidParameters(juce::ValueTree& parameters)
{
    std::set<juce::String> knownIds;
    for (const ParameterSpec& spec : parameterTable(kDefaultSynthOn, kDefaultHostSync))
        knownIds.insert(spec.id);

    for (int index = parameters.getNumChildren() - 1; index >= 0; --index)
    {
        const auto node = parameters.getChild(index);
        const bool valid = node.hasType(kParameterNodeType) &&
                           knownIds.count(node.getProperty(kParameterIdProperty).toString()) > 0 &&
                           isFiniteNumber(node.getProperty(kParameterValueProperty));
        if (!valid)
            parameters.removeChild(index, nullptr);
    }
}

void StateMigration::fillMissingParameters(juce::ValueTree& parameters)
{
    for (const ParameterSpec& spec : parameterTable(kDefaultSynthOn, kDefaultHostSync))
    {
        if (parameters.getChildWithProperty(kParameterIdProperty, spec.id).isValid())
            continue;

        juce::ValueTree node{kParameterNodeType};
        node.setProperty(kParameterIdProperty, spec.id, nullptr);
        node.setProperty(kParameterValueProperty, static_cast<double>(spec.defaultValue), nullptr);
        parameters.appendChild(node, nullptr);
    }
}

juce::ValueTree StateMigration::fromSchema1(const juce::ValueTree& root, const juce::Identifier& parameterType)
{
    auto migrated = root.createCopy();
    migrated.setProperty(schemaProperty, juce::String(kSecondSchema), nullptr);

    auto parameters = migrated.getChildWithName(parameterType);
    if (parameters.isValid())
    {
        useClassicPreview(parameters);
        fillMissingParameters(parameters);
    }
    return migrated;
}

juce::ValueTree StateMigration::fromSchema2(const juce::ValueTree& root, const juce::Identifier& parameterType)
{
    auto migrated = root.createCopy();
    migrated.setProperty(schemaProperty, juce::String(kCurrentSchema), nullptr);

    auto parameters = migrated.getChildWithName(parameterType);
    if (parameters.isValid())
    {
        resetSongParameters(parameters);
        useFreeSafety(parameters);
        fillMissingParameters(parameters);
    }
    return migrated;
}

juce::ValueTree StateMigration::toCurrentSchema(const juce::ValueTree& root, int schema,
                                                const juce::Identifier& parameterType)
{
    auto migrated = root;
    if (schema == kFirstSchema)
        migrated = fromSchema1(migrated, parameterType);
    if (schema <= kSecondSchema)
        migrated = fromSchema2(migrated, parameterType);
    return migrated;
}
}
