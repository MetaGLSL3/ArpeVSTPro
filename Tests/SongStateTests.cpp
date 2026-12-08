#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <vector>

#include <juce_events/juce_events.h>

#include "Core/Song/SongSettings.h"
#include "FactoryPresets.h"
#include "Plugin/ParameterCache.h"
#include "Plugin/Parameters.h"
#include "Plugin/Sound/InstrumentId.h"
#include "Plugin/StateMigration.h"
#include "Plugin/StateSerializer.h"
#include "PluginRig.h"
#include "Core/Song/SongBuilder.h"

namespace
{
namespace Ids = arpe::ParameterIds;
using arpe::SectionType;
using arpe::SongSettings;

constexpr double kTolerance = 0.0001;

struct ExpectedParameter
{
    const char* id;
    const char* name;
    const char* kind;
    double minimum;
    double maximum;
    double defaultValue;
    std::vector<const char*> choices;
};

const std::vector<ExpectedParameter>& songTable()
{
    static const std::vector<ExpectedParameter> table{
        {"songOn", "Song Mode", "toggle", 0, 1, 0, {}},
        {"songSource", "Song Source", "choice", 0, 1, 0, {"Style Template", "My Progression"}},
        {"songStyle",
         "Song Style",
         "choice",
         0,
         11,
         6,
         {"Bebop", "Ballad", "Blues", "Modal", "Latin", "Funk", "Pop", "Rock", "Ambient", "Classical", "Cinematic",
          "Lo-Fi"}},
        {"songRoot",
         "Base Note",
         "choice",
         0,
         11,
         3,
         {"A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#"}},
        {"songMode", "Mode", "choice", 0, 3, 0, {"Major", "Minor", "Dorian", "Mixolydian"}},
        {"songForm",
         "Form",
         "choice",
         0,
         4,
         1,
         {"Verse-Chorus", "Verse-Chorus-Bridge", "AABA", "Twelve Bar Blues", "Custom"}},
        {"songLengthUnit", "Length Unit", "choice", 0, 1, 0, {"Time", "Bars"}},
        {"songSeconds", "Length", "integer", 30, 1200, 180, {}},
        {"songBarsTarget", "Length (bars)", "integer", 8, 1024, 96, {}},
        {"songFit", "Fit Duration", "toggle", 0, 1, 1, {}},
        {"songIntroBars", "Intro Bars", "choice", 0, 4, 2, {"0", "2", "4", "8", "16"}},
        {"songVerses", "Verses", "integer", 0, 8, 2, {}},
        {"songVerseBars", "Verse Bars", "choice", 0, 5, 1, {"4", "8", "12", "16", "24", "32"}},
        {"songPreChorus", "Pre-Chorus", "toggle", 0, 1, 0, {}},
        {"songPreChorusBars", "Pre-Chorus Bars", "choice", 0, 2, 1, {"2", "4", "8"}},
        {"songChoruses", "Choruses", "integer", 0, 8, 3, {}},
        {"songChorusBars", "Chorus Bars", "choice", 0, 5, 1, {"4", "8", "12", "16", "24", "32"}},
        {"songBridges", "Bridge", "integer", 0, 2, 1, {}},
        {"songBridgeBars", "Bridge Bars", "choice", 0, 2, 1, {"4", "8", "16"}},
        {"songSolos", "Solos", "integer", 0, 2, 1, {}},
        {"songSoloBars", "Solo Bars", "choice", 0, 3, 1, {"4", "8", "16", "32"}},
        {"songBreakdown", "Breakdown", "toggle", 0, 1, 0, {}},
        {"songBreakdownBars", "Breakdown Bars", "choice", 0, 2, 1, {"4", "8", "16"}},
        {"songOutroBars", "Outro Bars", "choice", 0, 4, 2, {"0", "2", "4", "8", "16"}},
        {"songEnd", "At The End", "choice", 0, 2, 0, {"Stop", "Loop", "Hold Last Chord"}},
        {"songSeed", "Song Seed", "number", 0, 2147483647.0, 1, {}},
        {"songSeedLock", "Lock Seed", "toggle", 0, 1, 1, {}},
    };
    return table;
}

juce::var jsonEntry(const juce::var& parameters, const juce::String& id)
{
    for (int index = 0; index < parameters.size(); ++index)
        if (parameters[index]["id"].toString() == id)
            return parameters[index];
    return {};
}

bool near(double actual, double expected)
{
    return std::abs(actual - expected) <= kTolerance * std::max(1.0, std::abs(expected));
}

SongSettings songOf(arpe::PluginProcessor& processor)
{
    return arpe::ParameterCache{processor.parameters()}.build().song;
}

std::unique_ptr<juce::XmlElement> savedXml(arpe::PluginProcessor& processor)
{
    juce::MemoryBlock block;
    processor.getStateInformation(block);
    return juce::AudioProcessor::getXmlFromBinary(block.getData(), static_cast<int>(block.getSize()));
}
}

TEST_CASE("song parameters match the table in parameter_table.json", "[song][state][parameters]")
{
    const auto parsed = juce::JSON::parse(juce::File{ARPE_SCRIPTS_DIR}.getChildFile("parameter_table.json"));
    const auto parameters = parsed["parameters"];
    REQUIRE(parameters.isArray());

    for (const auto& expected : songTable())
    {
        INFO(expected.id);
        const auto entry = jsonEntry(parameters, expected.id);
        REQUIRE(entry.isObject());
        CHECK(entry["name"].toString() == expected.name);
        CHECK(entry["kind"].toString() == expected.kind);
        CHECK(static_cast<int>(entry["version"]) == Ids::kVersionTwo);
        CHECK(near(static_cast<double>(entry["minimum"]), expected.minimum));
        CHECK(near(static_cast<double>(entry["maximum"]), expected.maximum));
        CHECK(near(static_cast<double>(entry["default"]), expected.defaultValue));
        const auto choices = entry["choices"];
        REQUIRE(choices.size() == static_cast<int>(expected.choices.size()));
        for (std::size_t index = 0; index < expected.choices.size(); ++index)
            CHECK(choices[static_cast<int>(index)].toString() == expected.choices[index]);
    }

    int songParameters = 0;
    for (int index = 0; index < parameters.size(); ++index)
        songParameters += parameters[index]["id"].toString().startsWith("song") ? 1 : 0;
    CHECK(songParameters == static_cast<int>(songTable().size()));
}

TEST_CASE("the parameter cache reads the song parameters", "[song][state][parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    CHECK(songOf(*rig.processor) == SongSettings{});

    rig.set(Ids::songOn, 1.0f);
    rig.set(Ids::songRoot, 0.0f);
    rig.set(Ids::songMode, 1.0f);
    rig.set(Ids::songIntroBars, 4.0f);
    rig.set(Ids::songVerseBars, 5.0f);
    rig.set(Ids::songPreChorusBars, 2.0f);
    rig.set(Ids::songSoloBars, 3.0f);
    rig.set(Ids::songOutroBars, 0.0f);
    rig.set(Ids::songEnd, 2.0f);
    rig.set(Ids::songSeed, 2147483647.0f);

    const auto song = songOf(*rig.processor);
    CHECK(song.on);
    CHECK(song.key == arpe::SongKey{9, arpe::SongMode::Minor});
    CHECK(song.introBars == 16);
    CHECK(song.verseBars == 32);
    CHECK(song.preChorusBars == 8);
    CHECK(song.soloBars == 32);
    CHECK(song.outroBars == 0);
    CHECK(song.end == arpe::SongEnd::HoldLastChord);
    CHECK(song.seed == SongSettings::kMaximumSeed);

    constexpr std::array<std::uint8_t, arpe::kPitchClasses> kPitchClassOfChoice{9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7, 8};
    for (int choice = 0; choice < arpe::kPitchClasses; ++choice)
    {
        rig.set(Ids::songRoot, static_cast<float>(choice));
        CHECK(songOf(*rig.processor).key.root == kPitchClassOfChoice[static_cast<std::size_t>(choice)]);
    }
}

TEST_CASE("factory Song presets are schema 3 and build valid plans", "[song][presets]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    int found = 0;
    for (const auto& file : arpetest::factoryPresetFiles())
    {
        if (!file.getFileName().contains("Song "))
            continue;
        ++found;
        CHECK(file.getSize() < 16 * 1024);
        const auto xml = juce::XmlDocument::parse(file);
        REQUIRE(xml != nullptr);
        CHECK(xml->getIntAttribute("schema") == arpe::StateMigration::kCurrentSchema);
        CHECK(xml->getStringAttribute("category") == "Songs");
        arpetest::PluginRig rig;
        REQUIRE(rig.processor->loadPreset(file));
        const arpe::EngineSettings settings = rig.processor->currentSettings();
        CHECK(settings.song.on);
        arpe::SongInputs inputs;
        inputs.settings = settings.song;
        inputs.bpm = settings.bpm;
        inputs.meter = settings.meter;
        inputs.progression = rig.processor->progressionText().toStdString();
        arpe::SongPlan plan;
        arpe::SongBuilder::build(inputs, plan);
        CHECK(plan.totalBars > 0);
    }
    CHECK(found >= 24);
}

TEST_CASE("song sections with a count or length of zero are removed", "[song][state]")
{
    SongSettings song;
    CHECK(arpe::sectionCount(song, SectionType::Intro) == 1);
    CHECK(arpe::sectionCount(song, SectionType::Verse) == 2);
    CHECK(arpe::sectionCount(song, SectionType::PreChorus) == 0);
    CHECK(arpe::sectionCount(song, SectionType::Chorus) == 3);
    CHECK(arpe::sectionCount(song, SectionType::Bridge) == 1);
    CHECK(arpe::sectionCount(song, SectionType::Solo) == 1);
    CHECK(arpe::sectionCount(song, SectionType::Breakdown) == 0);
    CHECK(arpe::sectionCount(song, SectionType::Outro) == 1);
    CHECK(arpe::sectionBars(song, SectionType::Chorus) == 8);

    song.preChorus = true;
    song.breakdown = true;
    CHECK(arpe::sectionCount(song, SectionType::PreChorus) == 2);
    CHECK(arpe::sectionCount(song, SectionType::Breakdown) == 1);

    song.verses = 0;
    song.choruses = 0;
    song.bridges = 0;
    song.solos = 0;
    song.introBars = 0;
    song.outroBars = 0;
    for (int type = 0; type < arpe::kSectionTypeCount; ++type)
    {
        INFO("section " << type);
        const auto section = static_cast<SectionType>(type);
        CHECK(arpe::sectionCount(song, section) == (section == SectionType::Breakdown ? 1 : 0));
    }
}

TEST_CASE("schema 2 states load as schema 3 with Song Mode off and default song parameters", "[song][state][migration]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    int schemaTwoFiles = 0;
    for (const auto& file : arpetest::releaseTwoPresetFiles())
    {
        INFO(file.getFileName());
        const auto stored = juce::XmlDocument::parse(file);
        REQUIRE(stored != nullptr);
        if (stored->getIntAttribute("schema") != arpe::StateMigration::kSecondSchema)
            continue;
        ++schemaTwoFiles;

        arpetest::PluginRig rig;
        rig.set(Ids::songOn, 1.0f);
        rig.set(Ids::songVerses, 7.0f);
        REQUIRE(rig.processor->loadPreset(file));
        CHECK(songOf(*rig.processor) == SongSettings{});

        const auto xml = savedXml(*rig.processor);
        REQUIRE(xml != nullptr);
        CHECK(xml->getIntAttribute("schema") == arpe::StateMigration::kCurrentSchema);
        const auto* song = xml->getChildByName("Song");
        REQUIRE(song != nullptr);
        CHECK(song->hasAttribute(arpe::StateSerializer::songMatrixProperty.toString()));
        CHECK_FALSE(song->getBoolAttribute(arpe::StateSerializer::songModulationProperty.toString(), true));
    }
    CHECK(schemaTwoFiles > 0);
}

TEST_CASE("song parameters stored in a schema 2 state are reset by the migration", "[song][state][migration]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto schemaTwoFile = arpetest::schemaTwoPresetFile();
    REQUIRE(schemaTwoFile.existsAsFile());
    auto xml = juce::XmlDocument::parse(schemaTwoFile);
    REQUIRE(xml != nullptr);
    REQUIRE(xml->getIntAttribute("schema") == arpe::StateMigration::kSecondSchema);
    auto* parameters = xml->getChildByName("Parameters");
    REQUIRE(parameters != nullptr);
    auto* stray = parameters->createNewChildElement("PARAM");
    stray->setAttribute("id", Ids::songOn);
    stray->setAttribute("value", 1.0);

    const auto migrated = arpe::StateSerializer::fromXml(*xml, "Parameters");
    REQUIRE(migrated.has_value());
    const auto node = migrated->parameters.getChildWithProperty("id", Ids::songOn);
    REQUIRE(node.isValid());
    CHECK(static_cast<double>(node.getProperty("value")) == 0.0);
}

TEST_CASE("the song matrix is stored as song/matrix in the state tree", "[song][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    juce::MemoryBlock block;
    rig.processor->getStateInformation(block);
    const auto type = rig.processor->parameters().state.getType();
    auto loaded = arpe::StateSerializer::readBinary(block.getData(), static_cast<int>(block.getSize()), type);
    REQUIRE(loaded.has_value());
    auto state = *loaded;
    state.sections.song = juce::ValueTree{"Song"};
    state.sections.song.setProperty(arpe::StateSerializer::songMatrixProperty, "Chorus:Drums=Full", nullptr);

    const auto tree = arpe::StateSerializer::toTree(state);
    const auto song = tree.getChildWithName("Song");
    REQUIRE(song.isValid());
    CHECK(song.getProperty(arpe::StateSerializer::songMatrixProperty).toString() == "Chorus:Drums=Full");

    const auto xml = tree.createXml();
    REQUIRE(xml != nullptr);
    const auto restored = arpe::StateSerializer::fromXml(*xml, type);
    REQUIRE(restored.has_value());
    CHECK(restored->sections.song.getProperty(arpe::StateSerializer::songMatrixProperty).toString() ==
          "Chorus:Drums=Full");
}

TEST_CASE("schema 1 states migrate to schema 2 then 3 in one load", "[song][state][migration]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto xml = juce::XmlDocument::parse(juce::File{ARPE_SCHEMA_ONE_PRESET});
    REQUIRE(xml != nullptr);
    REQUIRE(xml->getIntAttribute("schema") == arpe::StateMigration::kFirstSchema);

    arpetest::PluginRig rig;
    rig.set(Ids::songOn, 1.0f);
    juce::MemoryBlock block;
    juce::AudioProcessor::copyXmlToBinary(*xml, block);
    rig.processor->setStateInformation(block.getData(), static_cast<int>(block.getSize()));

    CHECK(songOf(*rig.processor) == SongSettings{});
    const auto instrument = arpe::ParameterIds::part(arpe::PartId::Voices, arpe::PartField::Instrument);
    CHECK(rig.processor->parameters().getRawParameterValue(instrument)->load() ==
          static_cast<float>(arpe::InstrumentId::ClassicPreview));
    const auto saved = savedXml(*rig.processor);
    REQUIRE(saved != nullptr);
    CHECK(saved->getIntAttribute("schema") == arpe::StateMigration::kCurrentSchema);
}

TEST_CASE("the parameter cache reads the drum feel parameters", "[song][state][parameters]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    const auto defaults = rig.processor->currentSettings().drums;
    CHECK(defaults.variation == arpe::DrumSettings{}.variation);
    CHECK(defaults.feelMs == arpe::DrumSettings{}.feelMs);
    CHECK(defaults.humanize == arpe::DrumSettings{}.humanize);

    rig.set(Ids::drumVariation, 80.0f);
    rig.set(Ids::drumFeel, -12.0f);
    rig.set(Ids::drumHumanize, 100.0f);
    rig.set(Ids::swing, 40.0f);
    rig.set(Ids::bpm, 90.0f);
    const auto drums = rig.processor->currentSettings().drums;
    CHECK(std::abs(drums.variation - 0.8f) < kTolerance);
    CHECK(drums.feelMs == -12.0f);
    CHECK(drums.humanize == 1.0f);
    CHECK(std::abs(drums.swing - 0.4) < kTolerance);
    CHECK(drums.bpm == 90.0);

    rig.set(Ids::drumFeel, 500.0f);
    CHECK(rig.processor->currentSettings().drums.feelMs == 20.0f);
}
