#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

#include <juce_opengl/juce_opengl.h>

#include "AllocationGuard.h"
#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateSerializer.h"
#include "PluginRig.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>

namespace
{
using namespace arpetest;

constexpr double kSampleRate = 48000.0;
constexpr int kBenchmarkBlock = 128;
constexpr double kBenchmarkSeconds = 20.0;
constexpr double kMaximumRealTimeShare = 0.03;
constexpr double kSoakHours = 8.0;
constexpr double kSecondsPerHour = 3600.0;
constexpr int kSoakBlock = 512;
constexpr double kSettingsChangeSeconds = 600.0;
constexpr std::int64_t kMaximumMemoryGrowthBytes = 64 * 1024;
constexpr int kInstanceCount = 8;
constexpr int kSmallBlock = 64;
constexpr double kDenseBenchmarkSeconds = 10.0;
constexpr double kMaximumDenseShare = 0.15;
constexpr double kMaximumEightInstanceShare = 0.60;

using EventKey = std::tuple<std::int64_t, bool, int, int, int>;

std::vector<EventKey> keysOf(const std::vector<MidiEvent>& events)
{
    std::vector<EventKey> keys;
    keys.reserve(events.size());
    for (const auto& event : events)
        keys.emplace_back(event.sample, event.isNoteOn, event.channel, event.note, event.velocity);
    return keys;
}

void setParameter(arpe::PluginProcessor& processor, const juce::String& identifier, float value)
{
    auto* parameter = processor.parameters().getParameter(identifier);
    REQUIRE(parameter != nullptr);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void setHeavySettings(arpe::PluginProcessor& processor)
{
    setParameter(processor, Ids::play, 1.0f);
    setParameter(processor, Ids::synthOn, 1.0f);
    setParameter(processor, Ids::voiceCount, 8.0f);
    setParameter(processor, Ids::arpRate, 8.0f);
    setParameter(processor, Ids::arpRatchet, 4.0f);
    setParameter(processor, Ids::arpOctaves, 4.0f);
    setParameter(processor, Ids::improvRate, 8.0f);
    setParameter(processor, Ids::density, 100.0f);
    setParameter(processor, Ids::rest, 0.0f);
}

void setDenseBand(PluginRig& rig)
{
    rig.set(Ids::improvOn, 1.0f);
    rig.set(Ids::density, 100.0f);
    rig.set(Ids::rest, 0.0f);
    rig.set(Ids::arpRate, 5.0f);
    rig.set(Ids::compDensity, 100.0f);
    rig.set(Ids::drumComplexity, 100.0f);
    rig.set(Ids::voiceCount, 8.0f);
    for (int part = 0; part < arpe::kPartCount; ++part)
    {
        const auto id = static_cast<arpe::PartId>(part);
        rig.set(arpe::ParameterIds::part(id, arpe::PartField::Enabled), 1.0f);
        rig.set(arpe::ParameterIds::part(id, arpe::PartField::Delay), 30.0f);
        rig.set(arpe::ParameterIds::part(id, arpe::PartField::Reverb), 30.0f);
    }
}

double realTimeShare(std::vector<std::unique_ptr<PluginRig>>& rigs, double seconds)
{
    const int blocks = static_cast<int>(seconds * kSampleRate / kSmallBlock);
    const auto start = juce::Time::getHighResolutionTicks();
    for (int block = 0; block < blocks; ++block)
        for (auto& rig : rigs)
            rig->process(kSmallBlock);
    const double elapsed = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - start);
    return elapsed / (static_cast<double>(blocks) * kSmallBlock / kSampleRate);
}

std::vector<std::unique_ptr<PluginRig>> denseRigs(int count)
{
    std::vector<std::unique_ptr<PluginRig>> rigs;
    for (int instance = 0; instance < count; ++instance)
    {
        rigs.push_back(std::make_unique<PluginRig>(kSmallBlock, kSampleRate));
        setDenseBand(*rigs.back());
        rigs.back()->runSeconds(1.0);
    }
    return rigs;
}

int threadCount()
{
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    REQUIRE(snapshot != INVALID_HANDLE_VALUE);
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    int count = 0;
    const DWORD process = GetCurrentProcessId();
    for (BOOL found = Thread32First(snapshot, &entry); found; found = Thread32Next(snapshot, &entry))
        count += entry.th32OwnerProcessID == process ? 1 : 0;
    CloseHandle(snapshot);
    return count;
}

class NoteBalance
{
public:
    void scan(const juce::MidiBuffer& midi)
    {
        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();
            if (!message.isNoteOnOrOff())
                continue;
            auto& count = counts[{message.getChannel(), message.getNoteNumber()}];
            count += message.isNoteOn() ? 1 : -1;
            negative = negative || count < 0;
            noteOns += message.isNoteOn() ? 1 : 0;
        }
    }

    int sounding() const
    {
        int total = 0;
        for (const auto& [key, count] : counts)
            total += count > 0 ? count : 0;
        return total;
    }

    std::map<std::pair<int, int>, int> counts;
    bool negative = false;
    std::int64_t noteOns = 0;
};

struct ProcessHarness
{
    explicit ProcessHarness(int size) : blockSize(size), audio(2, size)
    {
        processor->prepareToPlay(kSampleRate, blockSize);
        midi.ensureSize(arpe::PluginProcessor::kMidiReservationBytes);
    }

    void block()
    {
        midi.clear();
        processor->processBlock(audio, midi);
        balance.scan(midi);
    }

    int blockSize;
    std::unique_ptr<arpe::PluginProcessor> processor = std::make_unique<arpe::PluginProcessor>();
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer midi;
    NoteBalance balance;
};

struct DirectorySnapshot
{
    static DirectorySnapshot of(const juce::File& folder)
    {
        DirectorySnapshot snapshot{folder.exists(), {}};
        if (snapshot.exists)
            for (const auto& entry : juce::RangedDirectoryIterator(folder, true, "*", juce::File::findFilesAndDirectories))
                snapshot.entries.push_back(entry.getFile().getFullPathName() + "|" +
                                           juce::String(entry.getModificationTime().toMilliseconds()));
        return snapshot;
    }

    friend bool operator==(const DirectorySnapshot&, const DirectorySnapshot&) = default;

    bool exists;
    std::vector<juce::String> entries;
};

std::vector<DirectorySnapshot> applicationFolders()
{
    const auto name = juce::String(JucePlugin_Name);
    return {DirectorySnapshot::of(arpe::StateSerializer::presetFolder()),
            DirectorySnapshot::of(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(name)),
            DirectorySnapshot::of(
                juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile(name))};
}

struct IdleTimer final : juce::Timer
{
    void timerCallback() override {}
};
}

TEST_CASE("MIDI processing stays under 3 percent of real time at 48 kHz and 128 samples", "[quality][benchmark]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    ProcessHarness harness{kBenchmarkBlock};
    setHeavySettings(*harness.processor);
    setParameter(*harness.processor, Ids::synthOn, 0.0f);

    const int warmUpBlocks = static_cast<int>(kSampleRate / kBenchmarkBlock);
    for (int block = 0; block < warmUpBlocks; ++block)
        harness.block();

    const int blocks = static_cast<int>(kBenchmarkSeconds * kSampleRate / kBenchmarkBlock);
    const auto start = juce::Time::getHighResolutionTicks();
    for (int block = 0; block < blocks; ++block)
        harness.block();
    const double elapsed = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - start);
    const double audioSeconds = static_cast<double>(blocks) * kBenchmarkBlock / kSampleRate;
    const double share = elapsed / audioSeconds;

    INFO("real-time share " << share * 100.0 << " %");
    CHECK(harness.balance.noteOns > 0);
    CHECK(share < kMaximumRealTimeShare);
}

TEST_CASE("all parts dense with internal sound stay under 15 percent of real time at 48 kHz and 64 samples",
          "[quality][benchmark]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rigs = denseRigs(1);
    const double share = realTimeShare(rigs, kDenseBenchmarkSeconds);
    INFO("real-time share " << share * 100.0 << " %");
    CHECK(rigs.front()->peak > 0.0f);
    CHECK(share <= kMaximumDenseShare);
}

TEST_CASE("eight dense instances together stay under 60 percent of real time at 48 kHz and 64 samples",
          "[quality][benchmark]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto rigs = denseRigs(kInstanceCount);
    const double share = realTimeShare(rigs, kDenseBenchmarkSeconds);
    INFO("real-time share of eight instances " << share * 100.0 << " %");
    for (const auto& rig : rigs)
        CHECK(rig->peak > 0.0f);
    CHECK(share <= kMaximumEightInstanceShare);
}

TEST_CASE("eight simulated hours leave no hanging note and no memory growth", "[quality][soak]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    ProcessHarness harness{kSoakBlock};
    auto& processor = *harness.processor;
    setParameter(processor, Ids::play, 1.0f);
    setParameter(processor, Ids::synthOn, 0.0f);
    setParameter(processor, Ids::improvOn, 1.0f);
    for (const auto part : {arpe::PartId::Bass, arpe::PartId::Comp, arpe::PartId::Drums})
        setParameter(processor, arpe::ParameterIds::part(part, arpe::PartField::Enabled), 1.0f);

    const auto blocksPerHour = static_cast<std::int64_t>(kSecondsPerHour * kSampleRate / kSoakBlock);
    const auto totalBlocks = static_cast<std::int64_t>(kSoakHours) * blocksPerHour;
    const auto blocksPerChange = static_cast<std::int64_t>(kSettingsChangeSeconds * kSampleRate / kSoakBlock);
    std::int64_t memoryAfterFirstHour = 0;
    int stops = 0;
    int stopsWithHangingNotes = 0;

    for (std::int64_t block = 0; block < totalBlocks; ++block)
    {
        if (block > 0 && block % blocksPerChange == 0)
        {
            const auto change = block / blocksPerChange;
            processor.loadFactoryProgression(static_cast<int>(change % arpe::kFactoryProgressions.size()));
            setParameter(processor, Ids::routing, static_cast<float>(change % 3));
            setParameter(processor, Ids::voiceCount, static_cast<float>(3 + change % 6));
            setParameter(processor, Ids::arpMode, static_cast<float>(change % 10));
            setParameter(processor, Ids::improvRate, static_cast<float>(change % 9));
            setParameter(processor, Ids::improvStyle, static_cast<float>(change % 12));
            setParameter(processor, Ids::improvInteraction, static_cast<float>(change % 5));
            setParameter(processor, Ids::play, 0.0f);
            harness.block();
            ++stops;
            stopsWithHangingNotes += harness.balance.sounding() > 0 ? 1 : 0;
            setParameter(processor, Ids::play, 1.0f);
        }

        harness.block();
        if (block == blocksPerHour)
            memoryAfterFirstHour = arpe::testing::AllocationGuard::liveBytes();
    }

    setParameter(processor, Ids::play, 0.0f);
    harness.block();
    const std::int64_t growth = arpe::testing::AllocationGuard::liveBytes() - memoryAfterFirstHour;

    INFO("memory growth " << growth << " bytes over " << stops << " stops, " << totalBlocks << " blocks, "
                           << harness.balance.noteOns << " note-ons");
    CHECK(harness.balance.noteOns > 0);
    CHECK_FALSE(harness.balance.negative);
    CHECK(stopsWithHangingNotes == 0);
    CHECK(harness.balance.sounding() == 0);
    CHECK(growth < kMaximumMemoryGrowthBytes);
}

TEST_CASE("an instance runs and closes without ever creating its editor", "[quality][host]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const int windowsBefore = juce::Desktop::getInstance().getNumComponents();
    {
        PluginRig rig;
        rig.runSeconds(2.0);
        juce::MemoryBlock stateData;
        rig.processor->getStateInformation(stateData);
        CHECK(rig.noteOnCount() > 0);
        CHECK(stateData.getSize() > 0);
        CHECK(rig.processor->getActiveEditor() == nullptr);
    }
    CHECK(juce::Desktop::getInstance().getNumComponents() == windowsBefore);
}

TEST_CASE("eight simultaneous instances run side by side and stay identical", "[quality][host]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::vector<std::unique_ptr<PluginRig>> rigs;
    for (int instance = 0; instance < kInstanceCount; ++instance)
        rigs.push_back(std::make_unique<PluginRig>());

    const int blocks = static_cast<int>(10.0 * kSampleRate / rigs.front()->blockSize);
    for (int block = 0; block < blocks; ++block)
        for (auto& rig : rigs)
            rig->process(rig->blockSize);

    const auto reference = keysOf(rigs.front()->events);
    REQUIRE_FALSE(reference.empty());
    for (const auto& rig : rigs)
        CHECK(keysOf(rig->events) == reference);
}

TEST_CASE("repeated prepare and release keeps the instance healthy", "[quality][host]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr std::array rates{44100.0, 48000.0, 96000.0};
    constexpr std::array sizes{64, 512, 1024};
    constexpr int cycles = 60;

    auto processor = std::make_unique<arpe::PluginProcessor>();
    setParameter(*processor, Ids::play, 1.0f);
    NoteBalance balance;
    juce::MidiBuffer midi;
    processor->setReleaseSink([&](const juce::MidiBuffer& released) { balance.scan(released); });

    for (int cycle = 0; cycle < cycles; ++cycle)
    {
        const double rate = rates[static_cast<std::size_t>(cycle) % rates.size()];
        const int size = sizes[static_cast<std::size_t>(cycle / 3) % sizes.size()];
        processor->prepareToPlay(rate, size);
        juce::AudioBuffer<float> audio(2, size);
        const int blocks = static_cast<int>(0.5 * rate / size);
        for (int block = 0; block < blocks; ++block)
        {
            midi.clear();
            processor->processBlock(audio, midi);
            balance.scan(midi);
        }
        processor->releaseResources();
        CHECK(balance.sounding() == 0);
    }

    CHECK(balance.noteOns > 0);
    CHECK_FALSE(balance.negative);
}

TEST_CASE("offline and real-time processing emit the same notes", "[quality][determinism]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig realTime{128};
    PluginRig offline{4096};
    offline.processor->setNonRealtime(true);

    realTime.runSeconds(30.0);
    offline.runSeconds(30.0);

    const auto expected = keysOf(realTime.events);
    REQUIRE_FALSE(expected.empty());
    CHECK(keysOf(offline.events) == expected);
}

TEST_CASE("MIDI is still emitted when the preview synth is off", "[quality]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig;
    rig.set(Ids::synthOn, 0.0f);
    rig.runSeconds(4.0);

    CHECK(rig.noteOnCount() > 0);
    CHECK(rig.peak == 0.0f);
}

TEST_CASE("the constructor shows no dialog, writes no file, starts no thread and creates no OpenGL object",
          "[quality][host]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    IdleTimer sharedTimerThread;
    sharedTimerThread.startTimer(1000);

    for (const auto type : {juce::AudioProcessor::wrapperType_VST3, juce::AudioProcessor::wrapperType_Standalone})
    {
        const int threadsBefore = threadCount();
        const int componentsBefore = juce::Desktop::getInstance().getNumComponents();
        const int windowsBefore = juce::TopLevelWindow::getNumTopLevelWindows();
        const auto foldersBefore = applicationFolders();

        juce::AudioProcessor::setTypeOfNextNewPlugin(type);
        auto processor = std::make_unique<arpe::PluginProcessor>();
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);

        CHECK(threadCount() == threadsBefore);
        CHECK(juce::Desktop::getInstance().getNumComponents() == componentsBefore);
        CHECK(juce::TopLevelWindow::getNumTopLevelWindows() == windowsBefore);
        CHECK(applicationFolders() == foldersBefore);
        CHECK(juce::OpenGLContext::getCurrentContext() == nullptr);
        CHECK(processor->getActiveEditor() == nullptr);
    }
    sharedTimerThread.stopTimer();
}
