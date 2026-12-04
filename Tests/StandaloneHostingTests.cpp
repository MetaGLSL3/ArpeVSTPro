#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

#include "Ui/PluginEditor.h"
#include "Ui/StandalonePanel.h"
#include "PluginRig.h"

namespace
{
using arpe::PartId;
using arpetest::PluginRig;
using arpetest::ScopedWrapperType;

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;
const juce::String kDeviceA{"device-a"};
const juce::String kDeviceB{"device-b"};

struct DeviceLog
{
    std::mutex mutex;
    std::map<juce::String, std::map<std::pair<int, int>, int>> held;
    std::map<juce::String, int> noteOns;

    void record(const juce::String& device, const juce::MidiMessage& message)
    {
        const std::lock_guard<std::mutex> lock(mutex);
        if (!message.isNoteOnOrOff())
            return;
        auto& count = held[device][{message.getChannel(), message.getNoteNumber()}];
        if (message.isNoteOn())
        {
            ++count;
            ++noteOns[device];
        }
        else
        {
            count = 0;
        }
    }

    int sounding(const juce::String& device)
    {
        const std::lock_guard<std::mutex> lock(mutex);
        int total = 0;
        for (const auto& [key, count] : held[device])
            total += count > 0 ? 1 : 0;
        return total;
    }

    int started(const juce::String& device)
    {
        const std::lock_guard<std::mutex> lock(mutex);
        return noteOns[device];
    }
};

std::unique_ptr<PluginRig> standaloneRig()
{
    const ScopedWrapperType scope{juce::AudioProcessor::wrapperType_Standalone};
    return std::make_unique<PluginRig>(kBlock, kRate);
}

std::unique_ptr<arpe::PluginProcessor> processorOfType(juce::AudioProcessor::WrapperType type)
{
    const ScopedWrapperType scope{type};
    return std::make_unique<arpe::PluginProcessor>();
}

juce::PluginDescription ownPlugin()
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, ARPE_VST3_BUNDLE);
    REQUIRE_FALSE(found.isEmpty());
    return *found[0];
}

juce::AudioProcessorParameter* parameterNamed(juce::AudioPluginInstance& plugin, const juce::String& name)
{
    constexpr int kNameLength = 64;
    for (auto* parameter : plugin.getParameters())
        if (parameter->getName(kNameLength) == name)
            return parameter;
    return nullptr;
}

int heldOnGlobal(const PluginRig& rig, int channel)
{
    int held = 0;
    for (const auto& key : rig.sounding(rig.position))
        held += key.first == channel ? 1 : 0;
    return held;
}

int noteOnsAfter(const PluginRig& rig, std::int64_t sample, int channel)
{
    int count = 0;
    for (const auto& event : rig.events)
        count += event.isNoteOn && event.sample >= sample && event.channel == channel ? 1 : 0;
    return count;
}

bool hasComponent(juce::Component& root, const juce::String& id)
{
    if (root.getComponentID() == id)
        return true;
    for (auto* child : root.getChildren())
        if (hasComponent(*child, id))
            return true;
    if (auto* tabs = dynamic_cast<juce::TabbedComponent*>(&root))
        for (int index = 0; index < tabs->getNumTabs(); ++index)
            if (auto* page = tabs->getTabContentComponent(index); page != nullptr && hasComponent(*page, id))
                return true;
    return false;
}
}

TEST_CASE("each part can send to its own MIDI device and notes are released on the old device", "[standalone][devices]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rig = standaloneRig();
    auto* router = rig->processor->partMidiRouter();
    REQUIRE(router != nullptr);
    DeviceLog log;
    router->setSenderForTesting([&log](const juce::String& device, const juce::MidiMessage& message) {
        log.record(device, message);
    });
    rig->onlyPart(arpetest::Ids::arpOn);
    const int arpChannel = 1;

    rig->runSeconds(1.0);
    constexpr int kMaximumWaitBlocks = 400;
    for (int block = 0; block < kMaximumWaitBlocks && heldOnGlobal(*rig, arpChannel) == 0; ++block)
        rig->process(kBlock);
    REQUIRE(heldOnGlobal(*rig, arpChannel) > 0);

    router->setDevice(PartId::Arp, kDeviceA);
    const auto switched = rig->position;
    rig->runSeconds(1.0);
    router->flush();
    CHECK(heldOnGlobal(*rig, arpChannel) == 0);
    CHECK(noteOnsAfter(*rig, switched, arpChannel) == 0);
    CHECK(log.started(kDeviceA) > 0);

    router->setDevice(PartId::Arp, kDeviceB);
    rig->runSeconds(1.0);
    router->flush();
    CHECK(log.sounding(kDeviceA) == 0);
    CHECK(log.started(kDeviceB) > 0);

    router->setDevice(PartId::Arp, {});
    const auto restored = rig->position;
    rig->runSeconds(1.0);
    router->flush();
    CHECK(log.sounding(kDeviceB) == 0);
    CHECK(noteOnsAfter(*rig, restored, arpChannel) > 0);
}

TEST_CASE("the per-part device choice is saved in the standalone settings", "[standalone][devices]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto first = processorOfType(juce::AudioProcessor::wrapperType_Standalone);
    first->partMidiRouter()->setDevice(PartId::Bass, kDeviceA);
    juce::PropertySet settings;
    first->partMidiRouter()->saveTo(settings);
    CHECK(settings.getValue(arpe::PartMidiRouter::settingsKey(PartId::Bass)) == kDeviceA);

    auto second = processorOfType(juce::AudioProcessor::wrapperType_Standalone);
    second->partMidiRouter()->loadFrom(settings);
    CHECK(second->partMidiRouter()->deviceOf(PartId::Bass) == kDeviceA);
    CHECK(second->partMidiRouter()->deviceOf(PartId::Drums).isEmpty());
}

TEST_CASE("the standalone hosts the freshly built VST3 and hears it", "[standalone][hosting]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rig = standaloneRig();
    auto* rack = rig->processor->hostedInstruments();
    REQUIRE(rack != nullptr);
    rig->set(arpetest::Ids::synthOn, 0.0f);
    REQUIRE(rack->load(PartId::Arp, ownPlugin()));
    auto* hosted = rack->instance(PartId::Arp);
    REQUIRE(hosted != nullptr);
    for (const juce::String name : {"Play", "Internal Sound"})
    {
        auto* parameter = parameterNamed(*hosted, name);
        REQUIRE(parameter != nullptr);
        parameter->setValueNotifyingHost(1.0f);
    }

    rig->runSeconds(2.0);
    CHECK(rig->peak > 0.001f);
    CHECK(rack->view(PartId::Arp).loaded);
    CHECK(rack->view(PartId::Arp).error.isEmpty());
}

TEST_CASE("saving and restoring a slot restores the hosted plugin state", "[standalone][hosting]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr float kStoredValue = 0.25f;
    juce::MemoryBlock saved;
    {
        auto processor = processorOfType(juce::AudioProcessor::wrapperType_Standalone);
        processor->prepareToPlay(kRate, kBlock);
        auto* rack = processor->hostedInstruments();
        REQUIRE(rack->load(PartId::Comp, ownPlugin()));
        rack->setBypassed(PartId::Comp, true);
        auto* tempo = parameterNamed(*rack->instance(PartId::Comp), "Tempo");
        REQUIRE(tempo != nullptr);
        tempo->setValueNotifyingHost(kStoredValue);
        processor->getStateInformation(saved);
    }

    auto restored = processorOfType(juce::AudioProcessor::wrapperType_Standalone);
    restored->prepareToPlay(kRate, kBlock);
    restored->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    auto* rack = restored->hostedInstruments();
    const auto view = rack->view(PartId::Comp);
    REQUIRE(view.loaded);
    CHECK(view.bypassed);
    auto* tempo = parameterNamed(*rack->instance(PartId::Comp), "Tempo");
    REQUIRE(tempo != nullptr);
    CHECK(std::abs(tempo->getValue() - kStoredValue) < 0.01f);
    CHECK_FALSE(rack->view(PartId::Voices).loaded);
}

TEST_CASE("a missing plugin file leaves the slot empty and shows the reason", "[standalone][hosting]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rig = standaloneRig();
    auto* rack = rig->processor->hostedInstruments();
    juce::PluginDescription missing;
    missing.name = "Missing Instrument";
    missing.pluginFormatName = "VST3";
    missing.fileOrIdentifier = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getChildFile("NoSuchInstrument.vst3")
                                   .getFullPathName();
    missing.isInstrument = true;

    CHECK_FALSE(rack->load(PartId::Drums, missing));
    const auto view = rack->view(PartId::Drums);
    CHECK_FALSE(view.loaded);
    CHECK(view.error.contains("Missing Instrument"));
    rig->runSeconds(0.5);
    CHECK(rig->noteOnCount() > 0);
}

TEST_CASE("only the standalone exposes per-part devices and hosted instruments", "[standalone][hosting][ui]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto plugin = processorOfType(juce::AudioProcessor::wrapperType_VST3);
    CHECK(plugin->hostedInstruments() == nullptr);
    CHECK(plugin->partMidiRouter() == nullptr);
    CHECK(plugin->pluginScanner() == nullptr);
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor{plugin->createEditor()};
        CHECK_FALSE(hasComponent(*editor, arpe::StandaloneRow::slotId(PartId::Voices)));
        CHECK_FALSE(hasComponent(*editor, arpe::StandaloneRow::deviceId(PartId::Voices)));
    }

    auto standalone = processorOfType(juce::AudioProcessor::wrapperType_Standalone);
    std::unique_ptr<juce::AudioProcessorEditor> editor{standalone->createEditor()};
    for (int part = 0; part < arpe::kPartCount; ++part)
    {
        CHECK(hasComponent(*editor, arpe::StandaloneRow::slotId(static_cast<PartId>(part))));
        CHECK(hasComponent(*editor, arpe::StandaloneRow::deviceId(static_cast<PartId>(part))));
    }
}

TEST_CASE("the plug-in scanner restores its cached results from the standalone settings", "[standalone][hosting]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::AudioPluginFormatManager formats;
    formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
    juce::PropertySet settings;
    {
        juce::KnownPluginList list;
        list.addType(ownPlugin());
        settings.setValue(arpe::PluginScanner::settingsKey, list.createXml().get());
    }
    arpe::PluginScanner scanner{formats, &settings};
    CHECK_FALSE(scanner.scanning());
    REQUIRE(scanner.instruments().size() == 1);
    CHECK(scanner.instruments()[0].name == ownPlugin().name);
    CHECK(arpe::PluginScanner::deadMansPedal().getFileName().isNotEmpty());
}
