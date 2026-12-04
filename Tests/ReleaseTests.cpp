#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <utility>

#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/Standalone/PartMidiRouter.h"
#include "PluginRig.h"

namespace
{
using namespace arpetest;

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;
constexpr double kWarmUpSeconds = 3.0;
constexpr double kAfterSeconds = 1.0;
constexpr int kSingleChannelRouting = 2;
constexpr double kJumpBeats = 37.0;
constexpr double kBpm = 120.0;
constexpr double kSecondsPerMinute = 60.0;
const juce::String kDeviceA{"device-a"};
const juce::String kDeviceB{"device-b"};

void enableEveryPart(PluginRig& rig)
{
    for (int index = 0; index < arpe::kPartCount; ++index)
        rig.set(Ids::part(static_cast<arpe::PartId>(index), arpe::PartField::Enabled), 1.0f);
    rig.set(Ids::compPattern, 0.0f);
    rig.set(Ids::density, 100.0f);
    rig.set(Ids::rest, 0.0f);
}

std::unique_ptr<PluginRig> everyPartRig(juce::AudioProcessor::WrapperType type = juce::AudioProcessor::wrapperType_VST3)
{
    const ScopedWrapperType scope{type};
    auto rig = std::make_unique<PluginRig>(kBlock, kRate);
    enableEveryPart(*rig);
    return rig;
}

std::set<int> soundingChannels(const PluginRig& rig)
{
    std::set<int> channels;
    for (const auto& key : rig.sounding(rig.position))
        channels.insert(key.first);
    return channels;
}

void warmUp(PluginRig& rig)
{
    rig.runSeconds(kWarmUpSeconds);
    REQUIRE(soundingChannels(rig).size() > 1);
}

class SinkLog
{
public:
    void scan(const juce::MidiBuffer& buffer)
    {
        for (const auto metadata : buffer)
        {
            const auto message = metadata.getMessage();
            if (message.isNoteOff())
                released.insert({message.getChannel(), message.getNoteNumber()});
            noteOns += message.isNoteOn() ? 1 : 0;
        }
    }

    std::set<NoteKey> released;
    int noteOns = 0;
};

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
        count = message.isNoteOn() ? count + 1 : 0;
        noteOns[device] += message.isNoteOn() ? 1 : 0;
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
}

TEST_CASE("every sounding note of every part is released on stop, jump, routing change, mute, bypass, panic and quit",
          "[quality][release]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;

    SECTION("stop")
    {
        auto rig = everyPartRig();
        warmUp(*rig);
        rig->set(Ids::play, 0.0f);
        rig->process(kBlock);
        CHECK(rig->sounding(rig->position).empty());
    }

    SECTION("host jump")
    {
        auto rig = everyPartRig();
        FakePlayHead playHead;
        rig->processor->setPlayHead(&playHead);
        juce::AudioPlayHead::PositionInfo info;
        info.setBpm(kBpm);
        info.setIsPlaying(true);
        const double beatsPerBlock = kBlock * kBpm / (kSecondsPerMinute * kRate);
        double ppq = 0.0;
        const int blocks = static_cast<int>(kWarmUpSeconds * kRate / kBlock);
        for (int block = 0; block < blocks; ++block)
        {
            info.setPpqPosition(ppq);
            playHead.position = info;
            rig->process(kBlock);
            ppq += beatsPerBlock;
        }
        const auto before = rig->sounding(rig->position);
        REQUIRE_FALSE(before.empty());
        info.setPpqPosition(ppq + kJumpBeats);
        playHead.position = info;
        rig->process(kBlock);
        const auto released = rig->releasedAt(rig->lastBlockStart);
        for (const auto& note : before)
            CHECK(released.count(note) == 1);
        rig->processor->setPlayHead(nullptr);
    }

    SECTION("routing change")
    {
        auto rig = everyPartRig();
        warmUp(*rig);
        const auto before = rig->sounding(rig->position);
        rig->set(Ids::routing, static_cast<float>(kSingleChannelRouting));
        rig->process(kBlock);
        const auto released = rig->releasedAt(rig->lastBlockStart);
        for (const auto& note : before)
            CHECK(released.count(note) == 1);
    }

    SECTION("part mute")
    {
        for (int index = 0; index < arpe::kPartCount; ++index)
        {
            const auto part = static_cast<arpe::PartId>(index);
            INFO("part " << index);
            auto rig = everyPartRig();
            rig->runSeconds(kWarmUpSeconds);
            const int channel = static_cast<int>(
                rig->processor->parameters().getRawParameterValue(Ids::part(part, arpe::PartField::Channel))->load());
            rig->set(Ids::part(part, arpe::PartField::Mute), 1.0f);
            rig->runSeconds(kAfterSeconds);
            CHECK(soundingChannels(*rig).count(channel) == 0);
        }
    }

    SECTION("bypass")
    {
        auto rig = everyPartRig();
        warmUp(*rig);
        rig->process(kBlock, true);
        CHECK(rig->sounding(rig->position).empty());
        CHECK(rig->audio.getMagnitude(0, kBlock) == 0.0f);
    }

    SECTION("panic")
    {
        auto rig = everyPartRig();
        warmUp(*rig);
        rig->set(Ids::play, 0.0f);
        rig->processor->requestPanic();
        rig->process(kBlock);
        CHECK(rig->sounding(rig->position).empty());
    }

    SECTION("quit")
    {
        auto rig = everyPartRig(juce::AudioProcessor::wrapperType_Standalone);
        SinkLog sink;
        rig->processor->setReleaseSink([&sink](const juce::MidiBuffer& buffer) { sink.scan(buffer); });
        warmUp(*rig);
        const auto sounding = rig->sounding(rig->position);
        rig->processor->releaseResources();
        rig->processor.reset();
        CHECK(sink.released == sounding);
        CHECK(sink.noteOns == 0);
    }
}

TEST_CASE("every part releases its notes on the old device when its device changes", "[quality][release][devices]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rig = everyPartRig(juce::AudioProcessor::wrapperType_Standalone);
    auto* router = rig->processor->partMidiRouter();
    REQUIRE(router != nullptr);
    DeviceLog log;
    router->setSenderForTesting(
        [&log](const juce::String& device, const juce::MidiMessage& message) { log.record(device, message); });

    for (int index = 0; index < arpe::kPartCount; ++index)
        router->setDevice(static_cast<arpe::PartId>(index), kDeviceA);
    rig->runSeconds(kWarmUpSeconds);
    router->flush();
    REQUIRE(log.sounding(kDeviceA) > 0);

    for (int index = 0; index < arpe::kPartCount; ++index)
        router->setDevice(static_cast<arpe::PartId>(index), kDeviceB);
    rig->runSeconds(kAfterSeconds);
    router->flush();
    CHECK(log.sounding(kDeviceA) == 0);
    CHECK(log.started(kDeviceB) > 0);

    rig->processor->releaseResources();
    router->flush();
    CHECK(log.sounding(kDeviceB) == 0);
}
