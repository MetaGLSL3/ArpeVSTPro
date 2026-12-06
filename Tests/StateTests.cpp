#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <set>
#include <vector>

#include <juce_events/juce_events.h>

#include "Plugin/Parameters.h"
#include "Plugin/Sound/InstrumentId.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateMigration.h"
#include "Plugin/StateSerializer.h"
#include "FactoryPresets.h"
#include "PluginRig.h"

namespace
{
constexpr int kVersionOneCount = 46;
constexpr int kReleaseTwoCount = 129;
constexpr int kSongParameterCount = 27;
constexpr int kBandAndSafetyParameterCount = 9;
constexpr int kVersionTwoCount = kReleaseTwoCount + kSongParameterCount + kBandAndSafetyParameterCount;
constexpr int kRandomTreeCount = 10000;
constexpr std::uint64_t kFuzzSeed = 20260;
constexpr int kMinimumCasesPerSchema = 500;
constexpr float kSongRootValue = 7.0f;
constexpr float kSongSeedValue = 4242.0f;
constexpr int kMaximumDepth = 3;
constexpr int kMaximumChildren = 5;
constexpr int kRandomByteCount = 64;
constexpr float kSwingValue = 33.0f;
constexpr float kMeterValue = 5.0f;
constexpr float kChannelValue = 9.0f;
constexpr double kPlaySeconds = 1.0;

const juce::Identifier kParametersType{"Parameters"};

juce::File schemaOnePreset()
{
    const juce::File file{ARPE_SCHEMA_ONE_PRESET};
    REQUIRE(file.existsAsFile());
    return file;
}

float valueOf(arpe::PluginProcessor& processor, const juce::String& identifier)
{
    return processor.parameters().getRawParameterValue(identifier)->load();
}

juce::MemoryBlock binaryOf(const juce::XmlElement& xml)
{
    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary(xml, block);
    return block;
}

juce::MemoryBlock stateBlock(juce::AudioProcessor& processor)
{
    juce::MemoryBlock block;
    processor.getStateInformation(block);
    return block;
}

void load(juce::AudioProcessor& processor, const juce::MemoryBlock& block)
{
    processor.setStateInformation(block.getData(), static_cast<int>(block.getSize()));
}

const std::vector<juce::String>& elementNames()
{
    static const std::vector<juce::String> names{"ArpeVSTProState", "Parameters", "Progression", "Parts",
                                                 "Form",            "MidiLearn",  "HostedInstruments", "Favorites",
                                                 "Ui",              "PARAM",      "Other"};
    return names;
}

const std::vector<juce::String>& attributeNames()
{
    static const std::vector<juce::String> names{"schema", "id", "value", "text", "scale", "other"};
    return names;
}

const std::vector<juce::String>& attributeValues()
{
    static const std::vector<juce::String> values{
        "", "0", "1", "2", "3", "-1", "nan", "inf", "1e999", "-1e999", "abc", "0.5", "999999999999", "Cmaj7",
        "C G Am F", "Dm7 G7 Cmaj7 A7b9", "bpm", "swing", "meter", "arpChannel", "outputPart", "9999", "-9999"};
    return values;
}

template <typename T>
const T& pick(const std::vector<T>& values, juce::Random& random)
{
    return values[static_cast<std::size_t>(random.nextInt(static_cast<int>(values.size())))];
}

std::unique_ptr<juce::XmlElement> randomElement(juce::Random& random, int depth)
{
    auto element = std::make_unique<juce::XmlElement>(pick(elementNames(), random));
    const int attributes = random.nextInt(4);
    for (int index = 0; index < attributes; ++index)
        element->setAttribute(pick(attributeNames(), random), pick(attributeValues(), random));

    if (depth < kMaximumDepth)
    {
        const int children = random.nextInt(kMaximumChildren + 1);
        for (int index = 0; index < children; ++index)
            element->addChildElement(randomElement(random, depth + 1).release());
    }
    return element;
}

void collect(juce::XmlElement& element, std::vector<juce::XmlElement*>& found)
{
    found.push_back(&element);
    for (auto* child : element.getChildIterator())
        collect(*child, found);
}

std::unique_ptr<juce::XmlElement> mutated(const juce::XmlElement& baseline, juce::Random& random)
{
    auto copy = std::make_unique<juce::XmlElement>(baseline);
    const int mutations = 1 + random.nextInt(4);
    for (int index = 0; index < mutations; ++index)
    {
        std::vector<juce::XmlElement*> elements;
        collect(*copy, elements);
        auto* target = elements[static_cast<std::size_t>(random.nextInt(static_cast<int>(elements.size())))];
        switch (random.nextInt(4))
        {
        case 0:
            target->setAttribute(pick(attributeNames(), random), pick(attributeValues(), random));
            break;
        case 1:
            target->removeAttribute(pick(attributeNames(), random));
            break;
        case 2:
            target->addChildElement(randomElement(random, kMaximumDepth - 1).release());
            break;
        default:
            if (auto* child = target->getFirstChildElement())
                target->removeChildElement(child, true);
            break;
        }
    }
    return copy;
}
}

TEST_CASE("parameter versions: 1.x ids stay version 1 and new ids are version 2", "[state][parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;

    int versionOne = 0;
    int versionTwo = 0;
    std::set<juce::String> identifiers;
    for (auto* base : rig.processor->getParameters())
    {
        const auto* parameter = dynamic_cast<juce::RangedAudioParameter*>(base);
        REQUIRE(parameter != nullptr);
        CHECK(identifiers.insert(parameter->getParameterID()).second);
        if (parameter->getVersionHint() == arpe::ParameterIds::kVersion)
            ++versionOne;
        else if (parameter->getVersionHint() == arpe::ParameterIds::kVersionTwo)
            ++versionTwo;
    }
    CHECK(versionOne == kVersionOneCount);
    CHECK(versionTwo == kVersionTwoCount);

    const auto xml = juce::XmlDocument::parse(schemaOnePreset());
    REQUIRE(xml != nullptr);
    const auto* stored = xml->getChildByName("Parameters");
    REQUIRE(stored != nullptr);
    for (const auto* element : stored->getChildIterator())
    {
        const auto* parameter = rig.processor->parameters().getParameter(element->getStringAttribute("id"));
        REQUIRE(parameter != nullptr);
        CHECK(parameter->getVersionHint() == arpe::ParameterIds::kVersion);
    }
}

TEST_CASE("the parameter table is written to Scripts/parameter_table.json", "[state][parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    const auto table = arpe::parameterTable(true, true);
    REQUIRE(table.size() == static_cast<std::size_t>(rig.processor->getParameters().size()));

    const char* kinds[] = {"toggle", "integer", "choice", "number"};
    juce::Array<juce::var> entries;
    for (const auto& spec : table)
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty("id", spec.id);
        entry->setProperty("name", spec.name);
        entry->setProperty("version", spec.version);
        entry->setProperty("kind", juce::String(kinds[static_cast<int>(spec.kind)]));
        entry->setProperty("minimum", juce::String(spec.minimum, 4).getDoubleValue());
        entry->setProperty("maximum", juce::String(spec.maximum, 4).getDoubleValue());
        entry->setProperty("default", juce::String(spec.defaultValue, 4).getDoubleValue());
        juce::Array<juce::var> choices;
        for (const auto& choice : spec.choices)
            choices.add(choice);
        entry->setProperty("choices", choices);
        entries.add(juce::var(entry));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty("parameters", entries);
    const auto text = juce::JSON::toString(juce::var(root), false) + "\n";

    const auto file = juce::File{ARPE_SCRIPTS_DIR}.getChildFile("parameter_table.json");
    if (!file.existsAsFile() || file.loadFileAsString().replace("\r\n", "\n") != text)
        REQUIRE(file.replaceWithText(text));

    const auto parsed = juce::JSON::parse(file);
    REQUIRE(parsed.isObject());
    CHECK(parsed["parameters"].size() == static_cast<int>(table.size()));
}

TEST_CASE("schema 1 presets migrate with defaults and keep stored values", "[state][migration]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto xml = juce::XmlDocument::parse(schemaOnePreset());
    REQUIRE(xml != nullptr);
    REQUIRE(xml->getStringAttribute("schema") == "1");

    auto* improv = xml->getChildByName("Parameters")->getChildByAttribute("id", arpetest::Ids::improvOn);
    REQUIRE(improv != nullptr);
    improv->setAttribute("value", 1);

    const auto migrated = arpe::StateSerializer::fromXml(*xml, kParametersType);
    REQUIRE(migrated.has_value());
    CHECK(migrated->parameters.getNumChildren() == kVersionOneCount + kVersionTwoCount);
    CHECK(migrated->sections.parts.hasType("Parts"));
    CHECK(migrated->sections.form.hasType("Form"));
    CHECK(migrated->sections.midiLearn.hasType("MidiLearn"));
    CHECK(migrated->sections.hostedInstruments.hasType("HostedInstruments"));
    CHECK(migrated->sections.favorites.hasType("Favorites"));

    arpetest::PluginRig rig;
    load(*rig.processor, binaryOf(*xml));
    CHECK(valueOf(*rig.processor, arpetest::Ids::improvOn) == 1.0f);
    CHECK(valueOf(*rig.processor, arpetest::Ids::meter) == static_cast<float>(arpe::MeterKind::FourFour));
    CHECK(valueOf(*rig.processor, arpe::ParameterIds::part(arpe::PartId::Arp, arpe::PartField::Channel)) == 1.0f);
    CHECK(valueOf(*rig.processor, arpe::ParameterIds::part(arpe::PartId::Bass, arpe::PartField::Enabled)) == 0.0f);
    CHECK(valueOf(*rig.processor, arpe::ParameterIds::part(arpe::PartId::Drums, arpe::PartField::Velocity)) == 100.0f);
    for (int part = 0; part < arpe::kPartCount; ++part)
        CHECK(valueOf(*rig.processor, arpe::ParameterIds::part(static_cast<arpe::PartId>(part),
                                                               arpe::PartField::Instrument)) ==
              static_cast<float>(arpe::InstrumentId::ClassicPreview));

    const auto saved = stateBlock(*rig.processor);
    const auto resaved = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(resaved != nullptr);
    CHECK(resaved->getStringAttribute("schema") == juce::String(arpe::StateMigration::kCurrentSchema));
}

TEST_CASE("an unknown future schema leaves the current state untouched", "[state][migration]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto xml = juce::XmlDocument::parse(schemaOnePreset());
    REQUIRE(xml != nullptr);
    xml->setAttribute("schema", juce::String(arpe::StateMigration::kCurrentSchema + 1));
    CHECK_FALSE(arpe::StateSerializer::fromXml(*xml, kParametersType).has_value());

    arpetest::PluginRig rig;
    rig.set(arpetest::Ids::swing, kSwingValue);
    const auto before = stateBlock(*rig.processor);
    load(*rig.processor, binaryOf(*xml));
    CHECK(stateBlock(*rig.processor) == before);

    xml->setAttribute("schema", "0");
    CHECK_FALSE(arpe::StateSerializer::fromXml(*xml, kParametersType).has_value());
    xml->removeAttribute("schema");
    CHECK_FALSE(arpe::StateSerializer::fromXml(*xml, kParametersType).has_value());
}

TEST_CASE("schema 3 state save, load and save is byte identical", "[state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig source;
    source.set(arpetest::Ids::swing, kSwingValue);
    source.set(arpe::ParameterIds::songOn, 1.0f);
    source.set(arpe::ParameterIds::songRoot, kSongRootValue);
    source.set(arpe::ParameterIds::songSeed, kSongSeedValue);
    source.set(arpetest::Ids::meter, kMeterValue);
    source.set(arpe::ParameterIds::part(arpe::PartId::Arp, arpe::PartField::Channel), kChannelValue);
    REQUIRE(source.processor->setProgressionText("Fmaj7#11 Em7 Dm7 Cmaj7"));

    const auto first = stateBlock(*source.processor);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(first.getData(), static_cast<int>(first.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getStringAttribute("schema") == juce::String(arpe::StateMigration::kCurrentSchema));
    for (const char* section : {"Parameters", "Progression", "Parts", "Form", "MidiLearn", "HostedInstruments",
                                "Favorites", "Song"})
        CHECK(xml->getChildByName(section) != nullptr);

    arpetest::PluginRig restored;
    load(*restored.processor, first);
    const auto second = stateBlock(*restored.processor);
    CHECK(second == first);

    arpetest::PluginRig again;
    load(*again.processor, second);
    CHECK(stateBlock(*again.processor) == first);
    CHECK(valueOf(*again.processor, arpetest::Ids::meter) == kMeterValue);
}

TEST_CASE("ten thousand random xml trees never crash setStateInformation", "[state][fuzz]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    const auto baseline = stateBlock(*rig.processor);
    const auto baselineXml = juce::AudioProcessor::getXmlFromBinary(baseline.getData(),
                                                                    static_cast<int>(baseline.getSize()));
    REQUIRE(baselineXml != nullptr);

    juce::Random random{static_cast<juce::int64>(kFuzzSeed)};
    for (int iteration = 0; iteration < kRandomTreeCount; ++iteration)
    {
        const int kind = random.nextInt(10);
        if (kind == 0)
        {
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(random.nextInt(kRandomByteCount)));
            for (auto& byte : bytes)
                byte = static_cast<std::uint8_t>(random.nextInt(256));
            rig.processor->setStateInformation(bytes.data(), static_cast<int>(bytes.size()));
            continue;
        }

        const auto tree = kind < 5 ? mutated(*baselineXml, random) : randomElement(random, 0);
        load(*rig.processor, binaryOf(*tree));
    }

    rig.runSeconds(kPlaySeconds);
    CHECK_NOTHROW(stateBlock(*rig.processor));
}

TEST_CASE("random schema 1 and schema 2 states always load into schema 3 without a crash", "[state][migration][fuzz]")
{
    constexpr int kMigrationCases = 3000;
    constexpr int kCheckBlock = 256;
    constexpr int kParameterMutations = 6;
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto schemaOne = juce::XmlDocument::parse(schemaOnePreset());
    REQUIRE(schemaOne != nullptr);
    const auto schemaTwoFile = arpetest::schemaTwoPresetFile();
    REQUIRE(schemaTwoFile.existsAsFile());
    const auto schemaTwo = juce::XmlDocument::parse(schemaTwoFile);
    REQUIRE(schemaTwo != nullptr);
    REQUIRE(schemaTwo->getIntAttribute("schema") == arpe::StateMigration::kSecondSchema);
    std::array<int, 2> perSchema{};

    arpetest::PluginRig rig{kCheckBlock};
    juce::Random random{static_cast<juce::int64>(kFuzzSeed + 1)};
    int migrated = 0;
    for (int iteration = 0; iteration < kMigrationCases; ++iteration)
    {
        const int schema = iteration % 2 == 0 ? arpe::StateMigration::kFirstSchema : arpe::StateMigration::kSecondSchema;
        ++perSchema[static_cast<std::size_t>(schema - 1)];
        auto tree = mutated(schema == arpe::StateMigration::kFirstSchema ? *schemaOne : *schemaTwo, random);
        if (auto* stored = tree->getChildByName("Parameters"))
            for (int change = random.nextInt(kParameterMutations + 1); change > 0; --change)
                if (auto* element = stored->getChildElement(random.nextInt(std::max(1, stored->getNumChildElements()))))
                    element->setAttribute(random.nextBool() ? "value" : "id", pick(attributeValues(), random));
        tree->setAttribute("schema", schema);

        const bool accepted = arpe::StateSerializer::fromXml(*tree, kParametersType).has_value();
        load(*rig.processor, binaryOf(*tree));
        migrated += accepted ? 1 : 0;

        const auto saved = stateBlock(*rig.processor);
        const auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
        REQUIRE(xml != nullptr);
        CHECK(xml->getStringAttribute("schema") == juce::String(arpe::StateMigration::kCurrentSchema));
        for (auto* parameter : rig.processor->getParameters())
        {
            const float value = parameter->getValue();
            CHECK((value >= 0.0f && value <= 1.0f));
        }
        rig.process(kCheckBlock);
    }
    CHECK(migrated > kMigrationCases / 4);
    CHECK(perSchema[0] >= kMinimumCasesPerSchema);
    CHECK(perSchema[1] >= kMinimumCasesPerSchema);
}
