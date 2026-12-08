#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include <juce_audio_devices/juce_audio_devices.h>

#include "Core/Random.h"
#include "FactoryPresets.h"
#include "Plugin/ParameterCache.h"
#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/PresetLibrary.h"
#include "Plugin/StateMigration.h"
#include "Plugin/SnapshotPublisher.h"
#include "PluginRig.h"

namespace
{
using namespace arpetest;

bool streamsMatch(const std::vector<MidiEvent>& a, const std::vector<MidiEvent>& b)
{
    for (std::size_t index = 0; index < std::min(a.size(), b.size()); ++index)
    {
        const bool same = a[index].isNoteOn == b[index].isNoteOn && a[index].channel == b[index].channel &&
                          a[index].note == b[index].note && a[index].velocity == b[index].velocity &&
                          std::llabs(a[index].sample - b[index].sample) <= 1;
        if (!same)
        {
            UNSCOPED_INFO("first difference at " << index << ": " << a[index].sample << " ch" << a[index].channel
                                                 << (a[index].isNoteOn ? " on " : " off ") << a[index].note << " vs "
                                                 << b[index].sample << " ch" << b[index].channel
                                                 << (b[index].isNoteOn ? " on " : " off ") << b[index].note);
            return false;
        }
    }

    if (a.size() != b.size())
    {
        UNSCOPED_INFO("sizes " << a.size() << " vs " << b.size());
        return false;
    }
    return true;
}

void checkReleasedAtBlockStart(const PluginRig& rig, const std::set<NoteKey>& before)
{
    REQUIRE_FALSE(before.empty());
    const auto released = rig.releasedAt(rig.lastBlockStart);
    for (const auto& note : before)
        CHECK(released.count(note) == 1);
}

juce::MemoryBlock stateOf(arpe::PluginProcessor& processor)
{
    juce::MemoryBlock block;
    processor.getStateInformation(block);
    return block;
}
}

TEST_CASE("default progression produces audio and MIDI note-ons", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    rig.runSeconds(2.0);

    CHECK(rig.processor->progressionText() ==
          arpe::StateSerializer::canonicalProgression(arpe::kFactoryProgressions[0].text));
    CHECK(rig.noteOnCount() > 0);
    CHECK(rig.peak > 0.01f);
    CHECK(rig.peak <= 1.0f);
}

TEST_CASE("note ranges keep at least two octaves", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    const arpe::ParameterCache cache{rig.processor->parameters()};

    CHECK(cache.build().voicing.low == 48);
    CHECK(cache.build().voicing.high == 84);

    rig.set(Ids::lowNote, 72.0f);
    rig.set(Ids::highNote, 60.0f);
    rig.set(Ids::improvLow, 84.0f);
    rig.set(Ids::improvHigh, 60.0f);
    const auto settings = cache.build();

    CHECK(settings.voicing.high == 96);
    CHECK(settings.improv.high == 108);
}

TEST_CASE("each routing sends every part to its channels", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    struct Case
    {
        float routing;
        const char* part;
        std::set<int> channels;
    };
    const Case cases[] = {
        {0.0f, Ids::voicesOn, {3}},          {0.0f, Ids::arpOn, {1}},  {0.0f, Ids::improvOn, {2}},
        {1.0f, Ids::voicesOn, {1, 2, 3, 4}}, {1.0f, Ids::arpOn, {9}},  {1.0f, Ids::improvOn, {10}},
        {2.0f, Ids::voicesOn, {1}},          {2.0f, Ids::arpOn, {1}},  {2.0f, Ids::improvOn, {1}},
    };

    for (const auto& routingCase : cases)
    {
        PluginRig rig;
        rig.set(Ids::routing, routingCase.routing);
        rig.onlyPart(routingCase.part);
        rig.runSeconds(4.0);

        INFO("routing " << routingCase.routing << " part " << routingCase.part);
        CHECK(rig.noteOnChannels() == routingCase.channels);
    }
}

namespace
{
std::unique_ptr<PluginRig> rigOfType(juce::AudioProcessor::WrapperType type)
{
    const ScopedWrapperType scope{type};
    return std::make_unique<PluginRig>();
}
}

TEST_CASE("standalone defaults turn host sync off and the preview synth on", "[processor][standalone]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    struct Case
    {
        juce::AudioProcessor::WrapperType type;
        bool hostSync;
        bool synthOn;
    };
    const Case cases[] = {{juce::AudioProcessor::wrapperType_Standalone, false, true},
                          {juce::AudioProcessor::wrapperType_VST3, true, false}};

    for (const auto& wrapperCase : cases)
    {
        std::unique_ptr<arpe::PluginProcessor> processor;
        {
            const ScopedWrapperType scope{wrapperCase.type};
            processor = std::make_unique<arpe::PluginProcessor>();
        }
        REQUIRE(processor->wrapperType == wrapperCase.type);
        CHECK((processor->parameters().getRawParameterValue(Ids::hostSync)->load() >= 0.5f) == wrapperCase.hostSync);
        CHECK((processor->parameters().getRawParameterValue(Ids::synthOn)->load() >= 0.5f) == wrapperCase.synthOn);
        CHECK(processor->parameters().getRawParameterValue(Ids::improvOn)->load() < 0.5f);
    }
}

TEST_CASE("standalone emits the three parts on the documented channels for each routing", "[processor][standalone]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    struct Case
    {
        float routing;
        std::set<int> channels;
    };
    const Case cases[] = {{0.0f, {1, 2, 3}}, {1.0f, {1, 2, 3, 4, 9, 10}}, {2.0f, {1}}};

    for (const auto& routingCase : cases)
    {
        auto rig = rigOfType(juce::AudioProcessor::wrapperType_Standalone);
        REQUIRE(rig->processor->wrapperType == juce::AudioProcessor::wrapperType_Standalone);
        rig->set(Ids::routing, routingCase.routing);
        rig->set(Ids::improvOn, 1.0f);
        rig->runSeconds(4.0);

        INFO("routing " << routingCase.routing);
        CHECK(rig->noteOnChannels() == routingCase.channels);
    }
}

TEST_CASE("releasing resources sends note-offs for every sounding note at once", "[processor][standalone]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rig = rigOfType(juce::AudioProcessor::wrapperType_Standalone);
    std::set<NoteKey> released;
    int noteOns = 0;
    rig->processor->setReleaseSink([&](const juce::MidiBuffer& buffer) {
        for (const auto metadata : buffer)
        {
            const auto message = metadata.getMessage();
            if (message.isNoteOff())
                released.insert({message.getChannel(), message.getNoteNumber()});
            noteOns += message.isNoteOn() ? 1 : 0;
        }
    });

    rig->runSeconds(2.0);
    const auto sounding = rig->sounding(rig->position);
    REQUIRE_FALSE(sounding.empty());

    rig->processor->releaseResources();

    CHECK(released == sounding);
    CHECK(noteOns == 0);
    CHECK(rig->processor->performanceEngine().heldVoiceCount() == 0);
}

TEST_CASE("standalone release without a running holder is harmless", "[processor][standalone]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rig = rigOfType(juce::AudioProcessor::wrapperType_Standalone);
    rig->runSeconds(2.0);
    rig->processor->releaseResources();
    rig->processor->prepareToPlay(rig->sampleRate, rig->blockSize);
    rig->runSeconds(1.0);
    CHECK(rig->noteOnCount() > 0);
}

TEST_CASE("audio backends are Windows Audio and DirectSound without ASIO", "[standalone]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::AudioDeviceManager manager;
    juce::OwnedArray<juce::AudioIODeviceType> types;
    manager.createAudioDeviceTypes(types);

    std::set<juce::String> names;
    for (const auto* type : types)
        names.insert(type->getTypeName());

    CHECK(names.count("Windows Audio") == 1);
    CHECK(names.count("DirectSound") == 1);
    CHECK(names.count("ASIO") == 0);
}

TEST_CASE("output parts filter MIDI and preview synth", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;

    PluginRig arpOnly;
    arpOnly.set(Ids::outputPart, 2.0f);
    arpOnly.runSeconds(4.0);
    CHECK(arpOnly.noteOnChannels() == std::set<int>{1});

    PluginRig voicesOnly;
    voicesOnly.set(Ids::outputPart, 1.0f);
    voicesOnly.runSeconds(4.0);
    CHECK(voicesOnly.noteOnChannels() == std::set<int>{3});

    PluginRig silent;
    silent.set(Ids::outputPart, 2.0f);
    silent.set(Ids::arpOn, 0.0f);
    silent.runSeconds(4.0);
    CHECK(silent.events.empty());
    CHECK(silent.peak == 0.0f);
}

TEST_CASE("instances with identical settings play identical streams", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto configure = [](PluginRig& rig) {
        rig.set(Ids::arpMode, 7.0f);
        rig.set(Ids::arpVelocity, 5.0f);
        rig.set(Ids::voiceCount, 6.0f);
        rig.set(Ids::leadingMode, 2.0f);
        rig.set(Ids::seed, 4242.0f);
    };

    PluginRig first(512);
    PluginRig second(512);
    PluginRig smallBlocks(64);
    configure(first);
    configure(second);
    configure(smallBlocks);

    first.runSeconds(30.0);
    second.runSeconds(30.0);
    smallBlocks.runSeconds(30.0);

    REQUIRE(first.noteOnCount() > 100);
    CHECK(streamsMatch(first.events, second.events));
    CHECK(streamsMatch(first.events, smallBlocks.events));
}

TEST_CASE("the improvisation engine plays the improv part on its channel and releases every note", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    rig.onlyPart(Ids::improvOn);
    rig.runSeconds(30.0);

    REQUIRE(rig.noteOnCount() > 40);
    CHECK(rig.noteOnChannels() == std::set<int>{2});

    std::map<NoteKey, int> counts;
    for (const auto& event : rig.events)
    {
        auto& count = counts[{event.channel, event.note}];
        count += event.isNoteOn ? 1 : -1;
        REQUIRE(count >= 0);
        REQUIRE(count <= 1);
        if (event.isNoteOn)
        {
            CHECK(event.note >= 60);
            CHECK(event.note <= 96);
        }
    }
}

TEST_CASE("lead input reaches the improviser in call and response", "[processor][interaction]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    rig.onlyPart(Ids::improvOn);
    rig.set(Ids::improvInteraction, 2.0f);
    rig.set(Ids::hostSync, 0.0f);
    rig.set(Ids::bpm, 120.0f);

    constexpr double kSamplesPerBeat = 24000.0;
    const auto sampleOf = [&](double beat) { return static_cast<std::int64_t>(std::llround(beat * kSamplesPerBeat)); };
    const std::vector<std::pair<double, int>> call{{8.0, 72}, {8.5, 74}, {9.0, 76}, {10.0, 79}};
    constexpr double kLength = 0.4;
    for (const auto& [beat, note] : call)
    {
        rig.scheduledInput.emplace_back(sampleOf(beat), juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(100)));
        rig.scheduledInput.emplace_back(sampleOf(beat + kLength), juce::MidiMessage::noteOff(1, note));
    }
    rig.runSeconds(10.0);

    const double callEnd = call.back().first + kLength;
    int answered = 0;
    for (const auto& event : rig.events)
    {
        if (!event.isNoteOn || event.channel != 2)
            continue;
        for (const auto& [beat, note] : call)
            REQUIRE_FALSE((event.sample >= sampleOf(beat) && event.sample < sampleOf(beat + kLength)));
        REQUIRE_FALSE((event.sample > sampleOf(callEnd) && event.sample < sampleOf(callEnd + 1.0)));
        answered += event.sample >= sampleOf(callEnd + 1.0) && event.sample <= sampleOf(callEnd + 2.0) ? 1 : 0;
    }
    CHECK(answered > 0);
}

TEST_CASE("lead input MIDI is forwarded byte-for-byte", "[processor][interaction]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    rig.onlyPart(Ids::improvOn);
    rig.set(Ids::improvInteraction, 2.0f);
    rig.set(Ids::hostSync, 0.0f);

    const std::vector<std::pair<int, juce::MidiMessage>> input{
        {10, juce::MidiMessage::noteOn(16, 72, static_cast<juce::uint8>(93))},
        {20, juce::MidiMessage::noteOn(16, 72, static_cast<juce::uint8>(101))},
        {30, juce::MidiMessage::noteOff(16, 72, static_cast<juce::uint8>(37))},
        {40, juce::MidiMessage::noteOff(16, 72, static_cast<juce::uint8>(53))},
        {50, juce::MidiMessage::noteOn(16, 84, static_cast<juce::uint8>(0))},
    };
    std::vector<std::pair<int, std::array<std::uint8_t, 3>>> expected;
    for (const auto& [sample, message] : input)
    {
        rig.scheduledInput.emplace_back(sample, message);
        std::array<std::uint8_t, 3> bytes{};
        std::copy_n(message.getRawData(), bytes.size(), bytes.begin());
        expected.emplace_back(sample, bytes);
    }

    rig.process(512);

    std::vector<std::pair<int, std::array<std::uint8_t, 3>>> actual;
    for (const auto metadata : rig.midi)
    {
        if (!metadata.getMessage().isNoteOnOrOff() || metadata.getMessage().getChannel() != 16)
            continue;
        REQUIRE(metadata.numBytes == 3);
        std::array<std::uint8_t, 3> bytes{};
        std::copy_n(metadata.data, bytes.size(), bytes.begin());
        actual.emplace_back(metadata.samplePosition, bytes);
    }
    CHECK(actual == expected);
}

TEST_CASE("blocks larger than announced are processed in chunks", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig chunked(64);
    PluginRig whole(1000);
    chunked.runSeconds(20.0, 1000);
    whole.runSeconds(20.0, 1000);

    REQUIRE(whole.noteOnCount() > 100);
    CHECK(streamsMatch(whole.events, chunked.events));
}

TEST_CASE("MIDI output stays within 512 events per block", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig(8192);
    rig.set(Ids::bpm, 240.0f);
    rig.set(Ids::voiceCount, 8.0f);
    rig.set(Ids::arpRate, 8.0f);
    rig.set(Ids::arpRatchet, 4.0f);
    rig.set(Ids::arpGate, 100.0f);
    rig.set(Ids::arpOctaves, 4.0f);
    rig.set(Ids::improvRate, 8.0f);
    rig.set(Ids::density, 100.0f);
    rig.set(Ids::rest, 0.0f);
    rig.set(Ids::pathSpan, 1.0f);
    rig.set(Ids::pathRate, 8.0f);

    constexpr int kHostBlock = 96000;
    int largest = 0;
    for (int block = 0; block < 6; ++block)
    {
        rig.process(kHostBlock);
        largest = std::max(largest, rig.midi.getNumEvents());
    }

    CHECK(largest > 400);
    CHECK(largest <= arpe::PluginProcessor::kMaxOutputEvents);

    rig.set(Ids::play, 0.0f);
    rig.process(8192);
    CHECK(rig.sounding(rig.position).empty());
}

TEST_CASE("every interaction mode releases the band and the solo on stop and locate", "[processor][interaction]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    for (float mode = 1.0f; mode <= 4.0f; mode += 1.0f)
    {
        INFO("interaction mode " << mode);
        PluginRig rig;
        FakePlayHead playHead;
        rig.processor->setPlayHead(&playHead);
        rig.set(Ids::improvOn, 1.0f);
        rig.set(Ids::improvInteraction, mode);
        for (const auto part : {arpe::PartId::Bass, arpe::PartId::Comp, arpe::PartId::Drums})
            rig.set(Ids::part(part, arpe::PartField::Enabled), 1.0f);
        juce::AudioPlayHead::PositionInfo info;
        info.setBpm(120.0);
        info.setIsPlaying(true);
        double ppq = 0.0;
        const auto advance = [&](int blocks) {
            for (int block = 0; block < blocks; ++block)
            {
                info.setPpqPosition(ppq);
                playHead.position = info;
                rig.process(512);
                ppq += 512.0 / 24000.0;
            }
        };
        advance(300);
        const auto beforeLocate = rig.sounding(rig.position);
        ppq = 64.0;
        const auto locateSample = rig.position;
        advance(1);
        for (const auto& key : beforeLocate)
            CHECK(std::any_of(rig.events.begin(), rig.events.end(), [&](const auto& event) {
                return !event.isNoteOn && event.sample == locateSample && event.channel == key.first &&
                       event.note == key.second;
            }));
        advance(100);
        info.setIsPlaying(false);
        advance(2);
        CHECK(rig.sounding(rig.position).empty());
    }
}

TEST_CASE("all notes are released on stop, jump, bypass and setting changes", "[processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;

    SECTION("stop")
    {
        PluginRig rig;
        rig.runSeconds(1.0);
        const auto before = rig.sounding(rig.position);
        rig.set(Ids::play, 0.0f);
        rig.process(512);
        checkReleasedAtBlockStart(rig, before);
        CHECK(rig.sounding(rig.position).empty());
    }

    SECTION("bypass")
    {
        PluginRig rig;
        rig.runSeconds(1.0);
        const auto before = rig.sounding(rig.position);
        rig.process(512, true);
        checkReleasedAtBlockStart(rig, before);
        CHECK(rig.sounding(rig.position).empty());
        CHECK(rig.audio.getMagnitude(0, 512) == 0.0f);
    }

    SECTION("progression change")
    {
        PluginRig rig;
        rig.runSeconds(1.0);
        const auto before = rig.sounding(rig.position);
        REQUIRE(rig.processor->setProgressionText("Am F C G"));
        rig.process(512);
        checkReleasedAtBlockStart(rig, before);
    }

    SECTION("routing change")
    {
        PluginRig rig;
        rig.runSeconds(1.0);
        const auto before = rig.sounding(rig.position);
        rig.set(Ids::routing, 1.0f);
        rig.process(512);
        checkReleasedAtBlockStart(rig, before);
    }

    SECTION("output part change")
    {
        PluginRig rig;
        rig.runSeconds(1.0);
        const auto before = rig.sounding(rig.position);
        rig.set(Ids::outputPart, 1.0f);
        rig.process(512);
        checkReleasedAtBlockStart(rig, before);
    }

    SECTION("release resources")
    {
        PluginRig rig;
        rig.runSeconds(1.0);
        const auto before = rig.sounding(rig.position);
        rig.processor->releaseResources();
        rig.processor->prepareToPlay(rig.sampleRate, rig.blockSize);
        rig.processor->prepareToPlay(rig.sampleRate, rig.blockSize);
        rig.process(512);
        checkReleasedAtBlockStart(rig, before);
    }

    SECTION("host jump")
    {
        PluginRig rig;
        FakePlayHead playHead;
        rig.processor->setPlayHead(&playHead);
        juce::AudioPlayHead::PositionInfo info;
        info.setBpm(120.0);
        info.setIsPlaying(true);

        double ppq = 0.0;
        for (int block = 0; block < 100; ++block)
        {
            info.setPpqPosition(ppq);
            playHead.position = info;
            rig.process(512);
            ppq += 512.0 / 24000.0;
        }

        const auto before = rig.sounding(rig.position);
        info.setPpqPosition(ppq + 37.0);
        playHead.position = info;
        rig.process(512);
        checkReleasedAtBlockStart(rig, before);
    }
}

TEST_CASE("state save, load, save is byte identical", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig source;
    source.set(Ids::bpm, 97.3f);
    source.set(Ids::temperature, 2.7f);
    source.set(Ids::arpMode, 4.0f);
    source.set(Ids::density, 63.0f);
    source.set(Ids::volume, -7.5f);
    REQUIRE(source.processor->setProgressionText("Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8"));
    source.processor->setUiScale(1.25f);

    const auto saved = stateOf(*source.processor);
    PluginRig restored;
    restored.processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    const auto resaved = stateOf(*restored.processor);

    CHECK(saved == resaved);
    CHECK(restored.processor->progressionText() == source.processor->progressionText());
    CHECK(restored.processor->uiScale() == 1.25f);
}

TEST_CASE("invalid state data leaves the current state untouched", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    REQUIRE(rig.processor->setProgressionText("Am F C G"));
    const auto original = stateOf(*rig.processor);

    arpe::Random random{77};
    std::vector<std::uint8_t> bytes;
    for (int attempt = 0; attempt < 3000; ++attempt)
    {
        bytes.resize(static_cast<std::size_t>(random.nextInt(600)));
        for (auto& byte : bytes)
            byte = static_cast<std::uint8_t>(random.nextInt(256));
        if (attempt % 3 == 0 && bytes.size() > 8)
            std::copy_n(static_cast<const std::uint8_t*>(original.getData()), 8, bytes.begin());
        rig.processor->setStateInformation(bytes.data(), static_cast<int>(bytes.size()));
    }

    const juce::String wrongSchema = "<ArpeVSTProState schema=\"2\"><Progression text=\"C\"/></ArpeVSTProState>";
    juce::MemoryBlock wrong;
    juce::AudioProcessor::copyXmlToBinary(*juce::parseXML(wrongSchema), wrong);
    rig.processor->setStateInformation(wrong.getData(), static_cast<int>(wrong.getSize()));
    rig.processor->setStateInformation(nullptr, 0);

    CHECK(stateOf(*rig.processor) == original);
}

TEST_CASE("factory progressions parse and load", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    for (int index = 0; index < static_cast<int>(arpe::kFactoryProgressions.size()); ++index)
    {
        CHECK(arpe::StateSerializer::isValidProgression(arpe::kFactoryProgressions[static_cast<std::size_t>(index)].text));
        CHECK(rig.processor->loadFactoryProgression(index));
    }
    CHECK_FALSE(rig.processor->loadFactoryProgression(static_cast<int>(arpe::kFactoryProgressions.size())));
    CHECK_FALSE(rig.processor->setProgressionText("Cmaj7 H7"));
}

TEST_CASE("the improvisation corpus includes every factory progression", "[processor][state][presets]")
{
    constexpr std::size_t kMinimumFactoryProgressions = 16;
    STATIC_REQUIRE(arpe::kFactoryProgressions.size() >= kMinimumFactoryProgressions);

    juce::StringArray corpus;
    juce::File{ARPE_IMPROV_CORPUS}.readLines(corpus);
    corpus.removeEmptyStrings();
    REQUIRE(corpus.size() >= static_cast<int>(arpe::kFactoryProgressions.size()));
    for (const auto& progression : arpe::kFactoryProgressions)
    {
        const auto expected = juce::String(progression.name) + "|" + progression.text;
        INFO(expected.toStdString());
        CHECK(corpus.contains(expected));
    }
}

TEST_CASE("user presets round trip through an arpepreset file", "[processor][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getNonexistentChildFile("ArpeTestPreset", arpe::StateSerializer::presetExtension);

    PluginRig rig;
    rig.set(Ids::swing, 33.0f);
    REQUIRE(rig.processor->setProgressionText("Fmaj7#11 Em7 Dm7 Cmaj7"));
    REQUIRE(rig.processor->savePreset(file));
    const auto saved = stateOf(*rig.processor);

    rig.set(Ids::swing, 0.0f);
    REQUIRE(rig.processor->setProgressionText("Am F C G"));
    rig.processor->setUiScale(2.0f);
    REQUIRE(rig.processor->loadPreset(file));

    CHECK(rig.processor->uiScale() == 2.0f);
    rig.processor->setUiScale(1.0f);
    CHECK(stateOf(*rig.processor) == saved);
    CHECK(file.deleteFile());
}

namespace
{
constexpr std::array<double, 8> kQuarterBeatsPerBar{2.0, 3.0, 4.0, 5.0, 3.0, 3.5, 4.5, 6.0};
constexpr double kBarsToFirstNotes = 4.0;
constexpr double kSecondsPerMinute = 60.0;

double secondsForBars(arpe::PluginProcessor& processor, double bars)
{
    auto& state = processor.parameters();
    const auto meter = static_cast<std::size_t>(state.getRawParameterValue(Ids::meter)->load());
    const double bpm = state.getRawParameterValue(Ids::bpm)->load();
    return bars * kQuarterBeatsPerBar[meter] * kSecondsPerMinute / bpm;
}

std::set<int> enabledPartChannels(arpe::PluginProcessor& processor)
{
    auto& state = processor.parameters();
    std::set<int> channels;
    for (int index = 0; index < arpe::kPartCount; ++index)
    {
        const auto part = static_cast<arpe::PartId>(index);
        if (state.getRawParameterValue(Ids::part(part, arpe::PartField::Enabled))->load() > 0.5f)
            channels.insert(static_cast<int>(state.getRawParameterValue(Ids::part(part, arpe::PartField::Channel))->load()));
    }
    return channels;
}
}

TEST_CASE("factory preset files load every parameter exactly", "[processor][state][presets]")
{
    constexpr int kMinimumPresetCount = 60;
    constexpr int kMinimumPerCategory = 5;
    constexpr float kTolerance = 0.001f;

    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto files = arpetest::factoryPresetFiles();
    REQUIRE(files.size() >= kMinimumPresetCount);

    std::map<juce::String, int> perCategory;
    int legacyCount = 0;
    for (const auto& file : files)
    {
        INFO(file.getFileName());
        const auto xml = juce::XmlDocument::parse(file);
        REQUIRE(xml != nullptr);
        const int schema = xml->getIntAttribute("schema");
        CHECK((schema == arpe::StateMigration::kSecondSchema || schema == arpe::StateMigration::kCurrentSchema));
        const auto* stored = xml->getChildByName("Parameters");
        REQUIRE(stored != nullptr);

        PluginRig rig;
        REQUIRE(rig.processor->loadPreset(file));
        if (rig.processor->currentSettings().song.on)
        {
            const auto settings = rig.processor->currentSettings();
            INFO("preset " << file.getFileName()
                 << " arp=" << settings.parts[arpe::indexOf(arpe::PartId::Arp)].enabled
                 << " improv=" << settings.parts[arpe::indexOf(arpe::PartId::Improv)].enabled
                 << " bass=" << settings.parts[arpe::indexOf(arpe::PartId::Bass)].enabled
                 << " comp=" << settings.parts[arpe::indexOf(arpe::PartId::Comp)].enabled
                 << " drums=" << settings.parts[arpe::indexOf(arpe::PartId::Drums)].enabled);
        }
        const auto& metadata = rig.processor->presetMetadata();
        CHECK(arpe::PresetLibrary::categories().contains(metadata.category));
        CHECK(!metadata.tags.isEmpty());
        CHECK(metadata.description.isNotEmpty());
        ++perCategory[metadata.category];

        if (arpetest::isLegacyPreset(file))
        {
            ++legacyCount;
            CHECK(rig.processor->parameters().getRawParameterValue(Ids::improvOn)->load() < 0.5f);
        }

        for (auto* parameter : rig.processor->getParameters())
        {
            const auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
            REQUIRE(ranged != nullptr);
            INFO(ranged->getParameterID());
            const auto* element = stored->getChildByAttribute("id", ranged->getParameterID());
            const auto parameterId = ranged->getParameterID();
            const bool addedBySchemaThree = parameterId.startsWith("song") || parameterId == Ids::drumVariation ||
                                            parameterId == Ids::drumFeel || parameterId == Ids::drumHumanize ||
                                            parameterId == Ids::drumSongAware || parameterId == Ids::drumLockBass ||
                                            parameterId == Ids::drumGhost || parameterId == Ids::drumHiHatOpen ||
                                            parameterId == Ids::drumFillStyle || parameterId == Ids::improvSafety;
            if (element == nullptr && schema == arpe::StateMigration::kSecondSchema && addedBySchemaThree)
            {
                if (parameterId == Ids::improvSafety)
                    CHECK(ranged->convertFrom0to1(ranged->getValue()) ==
                          static_cast<float>(arpe::ImprovSafety::Free));
                else
                    CHECK(ranged->getValue() == ranged->getDefaultValue());
                continue;
            }
            REQUIRE(element != nullptr);
            const auto expected = static_cast<float>(element->getDoubleAttribute("value"));
            CHECK(std::abs(ranged->convertFrom0to1(ranged->getValue()) - expected) < kTolerance);
        }

        CHECK(rig.processor->progressionText() ==
              arpe::StateSerializer::canonicalProgression(
                  xml->getChildByName("Progression")->getStringAttribute("text")));
    }

    CHECK(legacyCount == arpetest::legacyPresetNames().size());
    for (const auto& category : arpe::PresetLibrary::categories())
    {
        INFO(category);
        CHECK(perCategory[category] >= kMinimumPerCategory);
    }
}

TEST_CASE("every factory preset that plays a progression sounds on each enabled part within 4 bars",
          "[processor][state][presets]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    for (const auto& file : arpetest::factoryPresetFiles())
    {
        INFO(file.getFileName());
        PluginRig rig;
        REQUIRE(rig.processor->loadPreset(file));
        if (rig.processor->currentSettings().song.on)
            continue;
        const bool followsProgression =
            rig.processor->parameters().getRawParameterValue(Ids::chordSource)->load() == 0.0f;
        if (!followsProgression)
            continue;

        rig.set(Ids::hostSync, 0.0f);
        rig.set(Ids::play, 1.0f);
        rig.runSeconds(secondsForBars(*rig.processor, kBarsToFirstNotes));
        const auto expected = enabledPartChannels(*rig.processor);
        REQUIRE(!expected.empty());
        const auto played = rig.noteOnChannels();
        for (const int channel : expected)
        {
            INFO("channel " << channel);
            CHECK(played.count(channel) == 1);
        }
    }
}

namespace
{
constexpr std::uint32_t kNoteMask = 0x7F;
constexpr std::uint32_t kBeatMask = 0xFFFF;

void stampSnapshot(arpe::ChordVoiceSnapshot& snapshot, std::uint32_t stamp)
{
    snapshot.ppq = static_cast<double>(stamp);
    snapshot.chordIndex = stamp;
    snapshot.progressionRevision = stamp;
    for (std::size_t voice = 0; voice < snapshot.voices.size(); ++voice)
    {
        snapshot.voices[voice].currentNote = static_cast<std::uint8_t>((stamp + voice) & kNoteMask);
        snapshot.voices[voice].waypoints.back().beat = static_cast<float>(stamp & kBeatMask);
    }
}

bool isWhole(const arpe::ChordVoiceSnapshot& snapshot)
{
    const std::uint32_t stamp = snapshot.chordIndex;
    if (snapshot.ppq != static_cast<double>(stamp) || snapshot.progressionRevision != stamp)
        return false;
    for (std::size_t voice = 0; voice < snapshot.voices.size(); ++voice)
    {
        if (snapshot.voices[voice].currentNote != static_cast<std::uint8_t>((stamp + voice) & kNoteMask))
            return false;
        if (snapshot.voices[voice].waypoints.back().beat != static_cast<float>(stamp & kBeatMask))
            return false;
    }
    return true;
}
}

TEST_CASE("snapshot bridge survives ten million publications", "[snapshot][concurrency]")
{
    constexpr std::uint32_t kPublications = 10'000'000;
    constexpr int kPopBatch = 64;
    auto publisher = std::make_unique<arpe::SnapshotPublisher>();
    std::atomic<bool> finished{false};
    std::atomic<int> torn{0};
    std::atomic<int> backwards{0};
    std::atomic<std::int64_t> received{0};
    std::atomic<std::int64_t> canvasReads{0};
    std::atomic<std::int64_t> interfaceReads{0};

    const auto readSnapshots = [&](bool canvas, std::atomic<std::int64_t>& reads) {
        std::uint32_t last = 0;
        const auto readOnce = [&] {
            const bool fresh = canvas ? publisher->pullForCanvas() : publisher->pullForInterface();
            if (!fresh)
                return;
            const auto& snapshot = canvas ? publisher->canvasSnapshot() : publisher->interfaceSnapshot();
            torn += isWhole(snapshot) ? 0 : 1;
            backwards += snapshot.chordIndex >= last ? 0 : 1;
            last = snapshot.chordIndex;
            ++reads;
        };
        while (!finished.load())
            readOnce();
        readOnce();
    };

    std::thread interfaceThread([&] { readSnapshots(false, interfaceReads); });
    std::thread canvasThread([&] { readSnapshots(true, canvasReads); });
    std::thread glowThread([&] {
        std::array<arpe::NoteVisualEvent, kPopBatch> batch{};
        double last = 0.0;
        const auto drain = [&] {
            const int count = publisher->noteQueue().pop(batch.data(), kPopBatch);
            for (int index = 0; index < count; ++index)
            {
                backwards += batch[static_cast<std::size_t>(index)].ppq > last ? 0 : 1;
                last = batch[static_cast<std::size_t>(index)].ppq;
            }
            received += count;
            return count;
        };
        while (!finished.load())
            drain();
        while (drain() > 0)
        {
        }
    });

    auto snapshot = std::make_unique<arpe::ChordVoiceSnapshot>();
    std::int64_t dropped = 0;
    for (std::uint32_t stamp = 1; stamp <= kPublications; ++stamp)
    {
        stampSnapshot(*snapshot, stamp);
        publisher->publish(*snapshot);
        const arpe::NoteVisualEvent event{static_cast<double>(stamp), 0.25f, 60, 100, 1, 0};
        dropped += publisher->pushNote(event) ? 0 : 1;
    }
    finished = true;
    interfaceThread.join();
    canvasThread.join();
    glowThread.join();

    CHECK(torn == 0);
    CHECK(backwards == 0);
    CHECK(received + dropped == kPublications);
    CHECK(canvasReads > 0);
    CHECK(interfaceReads > 0);
    REQUIRE(publisher->pullForCanvas() == false);
    CHECK(publisher->canvasSnapshot().chordIndex == kPublications);
    CHECK(publisher->interfaceSnapshot().chordIndex == kPublications);
}

TEST_CASE("note queue drops events when nobody reads it", "[snapshot]")
{
    auto queue = std::make_unique<arpe::NoteEventQueue>();
    int accepted = 0;
    for (int index = 0; index < 3 * arpe::NoteEventQueue::kCapacity; ++index)
        accepted += queue->push({static_cast<double>(index), 0.5f, 60, 100, 0, 0}) ? 1 : 0;

    CHECK(accepted == arpe::NoteEventQueue::kCapacity - 1);
    std::array<arpe::NoteVisualEvent, 8> batch{};
    REQUIRE(queue->pop(batch.data(), 8) == 8);
    CHECK(batch[0].ppq == 0.0);
    CHECK(batch[7].ppq == 7.0);
    CHECK(queue->push({9999.0, 0.5f, 60, 100, 0, 0}));
}

TEST_CASE("consumers extrapolate the playhead for at most 100 ms", "[snapshot]")
{
    arpe::ChordVoiceSnapshot snapshot{};
    snapshot.ppq = 8.0;
    snapshot.beatsPerMinute = 120.0f;

    CHECK(arpe::SnapshotPublisher::extrapolatedPpq(snapshot, 0.05) == 8.0);
    snapshot.playing = true;
    CHECK(std::abs(arpe::SnapshotPublisher::extrapolatedPpq(snapshot, 0.05) - 8.1) < 1e-9);
    CHECK(std::abs(arpe::SnapshotPublisher::extrapolatedPpq(snapshot, 1.0) - 8.2) < 1e-9);
    CHECK(arpe::SnapshotPublisher::extrapolatedPpq(snapshot, -1.0) == 8.0);
}

TEST_CASE("processor publishes chord, voice and note snapshots", "[processor][snapshot]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    rig.set(Ids::improvOn, 1.0f);
    rig.runSeconds(1.0);

    auto& publisher = rig.processor->snapshots();
    REQUIRE(publisher.pullForInterface());
    REQUIRE(publisher.pullForCanvas());
    const auto& snapshot = publisher.interfaceSnapshot();

    CHECK(snapshot.playing);
    CHECK(snapshot.beatsPerMinute == 120.0f);
    CHECK(snapshot.voiceCount == 4);
    CHECK(snapshot.chordLength == 4.0f);
    CHECK(snapshot.chordIndex == 0);
    CHECK(snapshot.currentRoot == 2);
    CHECK(snapshot.nextRoot == 7);
    CHECK(snapshot.progressionRevision > 0);
    CHECK(snapshot.ppq > 1.9);
    CHECK(snapshot.ppq < 2.0);
    CHECK(std::abs(snapshot.beatInChord - snapshot.ppq) < 1e-9);
    for (int voice = 0; voice < snapshot.voiceCount; ++voice)
    {
        const auto& state = snapshot.voices[static_cast<std::size_t>(voice)];
        CHECK(((snapshot.currentChordMask >> (state.currentNote % 12)) & 1) == 1);
        CHECK(state.waypointCount > 0);
    }

    std::array<arpe::NoteVisualEvent, arpe::NoteEventQueue::kCapacity> events{};
    const int count = publisher.noteQueue().pop(events.data(), arpe::NoteEventQueue::kCapacity);
    std::set<int> sources;
    for (int index = 0; index < count; ++index)
        sources.insert(events[static_cast<std::size_t>(index)].source);
    CHECK(count == rig.noteOnCount());
    CHECK(sources == std::set<int>{0, 1, 2});
}

TEST_CASE("the parameter cache reads intensity and solo build", "[processor][parameters]")
{
    PluginRig rig;
    const arpe::ParameterCache cache{rig.processor->parameters()};
    const auto defaults = cache.build();
    CHECK(std::abs(defaults.improv.intensity - 0.5f) < 1.0e-4f);
    CHECK_FALSE(defaults.improv.build);
    CHECK(defaults.improv.buildBars == 32);

    rig.set(Ids::improvIntensity, 80.0f);
    rig.set(Ids::improvBuild, 1.0f);
    rig.set(Ids::improvBuildBars, 64.0f);
    const auto settings = cache.build();
    CHECK(std::abs(settings.improv.intensity - 0.8f) < 1.0e-4f);
    CHECK(settings.improv.build);
    CHECK(settings.improv.buildBars == 64);
}
