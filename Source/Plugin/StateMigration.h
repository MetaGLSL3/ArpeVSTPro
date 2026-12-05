#pragma once

#include <optional>

#include <juce_data_structures/juce_data_structures.h>

namespace arpe
{
class StateMigration
{
public:
    static constexpr int kCurrentSchema = 3;
    static constexpr int kFirstSchema = 1;
    static constexpr int kSecondSchema = 2;

    static const juce::Identifier rootType;
    static const juce::Identifier schemaProperty;

    static std::optional<int> schemaOf(const juce::ValueTree& root);
    static juce::ValueTree fromSchema1(const juce::ValueTree& root, const juce::Identifier& parameterType);
    static juce::ValueTree fromSchema2(const juce::ValueTree& root, const juce::Identifier& parameterType);
    static juce::ValueTree toCurrentSchema(const juce::ValueTree& root, int schema,
                                           const juce::Identifier& parameterType);
    static void fillMissingParameters(juce::ValueTree& parameters);
    static void removeInvalidParameters(juce::ValueTree& parameters);
};
}
