#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "Core/Performance/EventScheduler.h"
#include "Core/Performance/Grid.h"
#include "Core/Random.h"
#include "Plugin/TransportClock.h"

namespace
{
struct RecordedMessage
{
    std::int64_t sample;
    bool isNoteOn;
    int channel;
    int note;
};

struct NoteSettings
{
    arpe::GridRate rate = arpe::GridRate::Sixteenth;
    double swing = 0.0;
    float lengthBeats = 0.3f;
    int noteSpread = 3;
    int channelSpread = 1;
};

class Rig
{
public:
    explicit Rig(double sampleRate) { clock.prepare(sampleRate); }

    void process(const arpe::HostTransport& host, bool hostSync, double bpm, bool play, int numSamples,
                 const NoteSettings& settings, arpe::Random* lengthRandom = nullptr)
    {
        output.clear();
        const auto block = clock.advance(host, hostSync, bpm, play, numSamples);
        lastBlock = block;

        if (block.didJump || (wasPlaying && !block.isPlaying))
            scheduler.releaseAll(0, output);
        wasPlaying = block.isPlaying;

        if (block.isPlaying)
        {
            const arpe::Grid grid{settings.rate, settings.swing};
            for (int index = 0; index < block.segmentCount; ++index)
            {
                const auto& segment = block.segments[static_cast<std::size_t>(index)];
                const arpe::BlockTiming timing{segment.ppqStart, segment.ppqEnd, block.samplesPerQuarter,
                                               segment.sampleStart, segment.numSamples};

                grid.forEachStep(segment.ppqStart, segment.ppqEnd, [&](const arpe::GridStep& step) {
                    const auto spread = static_cast<std::int64_t>(settings.noteSpread);
                    const int note = 60 + static_cast<int>(((step.index % spread) + spread) % spread);
                    const int channel = 1 + static_cast<int>(std::llabs(step.index) % settings.channelSpread);
                    const float length =
                        lengthRandom != nullptr ? lengthRandom->nextFloat() * 20.0f : settings.lengthBeats;
                    const arpe::NoteEvent event{step.ppq,
                                                static_cast<std::uint8_t>(note),
                                                100,
                                                static_cast<std::uint8_t>(channel),
                                                arpe::NoteSource::Arpeggio,
                                                length,
                                                0};
                    dropped += scheduler.playNote(event, timing, output) ? 0 : 1;
                });

                scheduler.finishSegment(timing, output);
            }
        }

        record(numSamples);
    }

    void releaseEverything()
    {
        output.clear();
        scheduler.releaseAll(0, output);
        record(0);
    }

    arpe::TransportClock clock;
    arpe::EventScheduler scheduler;
    arpe::MidiNoteMessages output;
    arpe::ClockBlock lastBlock{};
    std::vector<RecordedMessage> recorded;
    std::int64_t blockStartSample = 0;
    bool wasPlaying = false;
    int dropped = 0;

private:
    void record(int numSamples)
    {
        for (const auto& message : output)
            recorded.push_back({blockStartSample + message.sampleOffset, message.isNoteOn, message.channel,
                                message.note});
        blockStartSample += std::max(0, numSamples);
    }
};

std::vector<RecordedMessage> runInternalClock(double sampleRate, int blockSize, double seconds,
                                              const NoteSettings& settings)
{
    auto rig = std::make_unique<Rig>(sampleRate);
    const auto totalSamples = static_cast<std::int64_t>(sampleRate * seconds);

    for (std::int64_t done = 0; done < totalSamples; done += blockSize)
        rig->process({}, false, 120.0, true, static_cast<int>(std::min<std::int64_t>(blockSize, totalSamples - done)),
                     settings);

    return rig->recorded;
}

int compareStreams(const std::vector<RecordedMessage>& reference, const std::vector<RecordedMessage>& candidate)
{
    if (reference.size() != candidate.size())
    {
        for (std::size_t index = 0; index < std::min(reference.size(), candidate.size()); ++index)
        {
            const auto& a = reference[index];
            const auto& b = candidate[index];
            if (a.isNoteOn != b.isNoteOn || a.note != b.note || std::llabs(a.sample - b.sample) > 1)
            {
                UNSCOPED_INFO("first difference at " << index << ": " << a.sample << (a.isNoteOn ? " on " : " off ")
                                                     << a.note << " vs " << b.sample
                                                     << (b.isNoteOn ? " on " : " off ") << b.note);
                break;
            }
        }
        UNSCOPED_INFO("sizes " << reference.size() << " vs " << candidate.size() << " last "
                               << reference.back().sample << " vs " << candidate.back().sample);
        return -1;
    }

    int differences = 0;
    for (std::size_t index = 0; index < reference.size(); ++index)
    {
        const auto& a = reference[index];
        const auto& b = candidate[index];
        const bool same = a.isNoteOn == b.isNoteOn && a.channel == b.channel && a.note == b.note &&
                          std::llabs(a.sample - b.sample) <= 1;
        differences += same ? 0 : 1;
    }
    return differences;
}
}

namespace
{
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    juce::Optional<PositionInfo> position;
};
}

TEST_CASE("host transport is read through optional play head fields", "[clock]")
{
    CHECK_FALSE(arpe::TransportClock::readHost(nullptr).hasPosition);

    FakePlayHead playHead;
    CHECK_FALSE(arpe::TransportClock::readHost(&playHead).hasPosition);

    juce::AudioPlayHead::PositionInfo info;
    info.setBpm(97.0);
    playHead.position = info;
    CHECK_FALSE(arpe::TransportClock::readHost(&playHead).hasPosition);

    info.setPpqPosition(-2.5);
    info.setIsPlaying(true);
    info.setIsLooping(true);
    info.setLoopPoints(juce::AudioPlayHead::LoopPoints{4.0, 12.0});
    playHead.position = info;

    const auto host = arpe::TransportClock::readHost(&playHead);
    CHECK(host.hasPosition);
    CHECK(host.playing);
    CHECK(host.ppq == -2.5);
    CHECK(host.bpm == 97.0);
    CHECK(host.looping);
    CHECK(host.loopStart == 4.0);
    CHECK(host.loopEnd == 12.0);

    info.setBpm(juce::nullopt);
    playHead.position = info;
    CHECK(arpe::TransportClock::readHost(&playHead).bpm == 0.0);
}

TEST_CASE("grid rates are expressed in beats", "[grid]")
{
    CHECK(arpe::beatsPerStep(arpe::GridRate::Quarter) == 1.0);
    CHECK(arpe::beatsPerStep(arpe::GridRate::QuarterTriplet) == 2.0 / 3.0);
    CHECK(arpe::beatsPerStep(arpe::GridRate::Eighth) == 0.5);
    CHECK(arpe::beatsPerStep(arpe::GridRate::DottedEighth) == 0.75);
    CHECK(arpe::beatsPerStep(arpe::GridRate::EighthTriplet) == 1.0 / 3.0);
    CHECK(arpe::beatsPerStep(arpe::GridRate::Sixteenth) == 0.25);
    CHECK(arpe::beatsPerStep(arpe::GridRate::DottedSixteenth) == 0.375);
    CHECK(arpe::beatsPerStep(arpe::GridRate::SixteenthTriplet) == 1.0 / 6.0);
    CHECK(arpe::beatsPerStep(arpe::GridRate::ThirtySecond) == 0.125);
}

TEST_CASE("swing delays odd steps by a third of the swing amount", "[grid]")
{
    const arpe::Grid grid{arpe::GridRate::Eighth, 0.75};
    CHECK(grid.stepTime(0) == 0.0);
    CHECK(grid.stepTime(1) == 0.5 + 0.125);
    CHECK(grid.stepTime(2) == 1.0);
    CHECK(grid.stepTime(-1) == -0.5 + 0.125);

    const arpe::Grid clamped{arpe::GridRate::Eighth, 2.0};
    CHECK(clamped.stepTime(1) == 0.625);
}

TEST_CASE("grid steps fall in half-open blocks, negative positions included", "[grid]")
{
    const arpe::Grid grid{arpe::GridRate::Quarter, 0.0};
    std::vector<std::int64_t> indices;
    const auto collect = [&indices](const arpe::GridStep& step) { indices.push_back(step.index); };

    grid.forEachStep(-2.0, 0.0, collect);
    CHECK(indices == std::vector<std::int64_t>{-2, -1});

    indices.clear();
    grid.forEachStep(0.0, 1.0, collect);
    grid.forEachStep(1.0, 2.5, collect);
    CHECK(indices == std::vector<std::int64_t>{0, 1, 2});
}

TEST_CASE("sample offsets are rounded and clamped to the block", "[grid]")
{
    CHECK(arpe::Grid::sampleOffset(1.0, 1.0, 24000.0, 512) == 0);
    CHECK(arpe::Grid::sampleOffset(1.01, 1.0, 24000.0, 512) == 240);
    CHECK(arpe::Grid::sampleOffset(0.5, 1.0, 24000.0, 512) == 0);
    CHECK(arpe::Grid::sampleOffset(2.0, 1.0, 24000.0, 512) == 511);
    CHECK(arpe::Grid::sampleOffset(2.0, 1.0, 24000.0, 0) == 0);
}

TEST_CASE("internal clock starts at zero, holds when stopped and survives tempo changes", "[clock]")
{
    arpe::TransportClock clock;
    clock.prepare(48000.0);

    const auto first = clock.advance({}, false, 120.0, true, 24000);
    CHECK(first.ppqStart == 0.0);
    CHECK(first.ppqEnd == 1.0);
    CHECK(first.samplesPerQuarter == 24000.0);
    CHECK_FALSE(first.didJump);

    const auto faster = clock.advance({}, false, 240.0, true, 12000);
    CHECK(faster.ppqStart == 1.0);
    CHECK(faster.ppqEnd == 2.0);
    CHECK_FALSE(faster.didJump);

    clock.prepare(96000.0);
    const auto resampled = clock.advance({}, false, 240.0, true, 24000);
    CHECK(resampled.ppqStart == 2.0);
    CHECK(resampled.ppqEnd == 3.0);

    const auto stopped = clock.advance({}, false, 240.0, false, 24000);
    CHECK_FALSE(stopped.isPlaying);
    CHECK(stopped.ppqStart == 3.0);
    CHECK(stopped.ppqEnd == 3.0);

    const auto restarted = clock.advance({}, false, 240.0, true, 24000);
    CHECK(restarted.ppqStart == 0.0);
    CHECK(restarted.didJump);

    const auto empty = clock.advance({}, false, 240.0, true, 0);
    CHECK(empty.segmentCount == 0);
    CHECK(empty.ppqStart == empty.ppqEnd);
}

TEST_CASE("host position drives the clock and jumps are detected", "[clock]")
{
    arpe::TransportClock clock;
    clock.prepare(48000.0);
    arpe::HostTransport host{true, true, 8.0, 120.0, false, 0.0, 0.0};

    const auto first = clock.advance(host, true, 90.0, false, 4800);
    CHECK(first.isPlaying);
    CHECK(first.ppqStart == 8.0);
    CHECK(first.ppqEnd == 8.2);

    host.ppq = 8.2;
    CHECK_FALSE(clock.advance(host, true, 90.0, false, 4800).didJump);

    host.ppq = 32.0;
    CHECK(clock.advance(host, true, 90.0, false, 4800).didJump);

    host.ppq = -4.0;
    const auto preRoll = clock.advance(host, true, 90.0, false, 4800);
    CHECK(preRoll.didJump);
    CHECK(preRoll.ppqStart == -4.0);

    const arpe::HostTransport missing{};
    const auto fallback = clock.advance(missing, true, 120.0, true, 4800);
    CHECK(fallback.isPlaying);
    CHECK(fallback.ppqStart == 0.0);
}

TEST_CASE("a host loop crossing splits the block in two segments", "[clock]")
{
    arpe::TransportClock clock;
    clock.prepare(48000.0);
    arpe::HostTransport host{true, true, 3.9, 120.0, true, 0.0, 4.0};

    const auto block = clock.advance(host, true, 120.0, false, 4800);
    REQUIRE(block.segmentCount == 2);
    CHECK(block.segments[0].ppqStart == 3.9);
    CHECK(block.segments[0].ppqEnd == 4.0);
    CHECK(block.segments[0].sampleStart == 0);
    CHECK(block.segments[0].numSamples == 2400);
    CHECK(block.segments[1].ppqStart == 0.0);
    CHECK(std::abs(block.segments[1].ppqEnd - 0.1) < 1e-12);
    CHECK(block.segments[1].sampleStart == 2400);
    CHECK(block.segments[1].numSamples == 2400);

    host.ppq = block.ppqEnd;
    CHECK_FALSE(clock.advance(host, true, 120.0, false, 4800).didJump);
}

TEST_CASE("event stream is identical for every block size and sample rate", "[clock][scheduler]")
{
    NoteSettings settings;
    settings.rate = arpe::GridRate::SixteenthTriplet;
    settings.swing = 0.4;
    settings.lengthBeats = 0.3f;

    for (const double sampleRate : {44100.0, 48000.0, 96000.0, 192000.0})
    {
        const auto reference = runInternalClock(sampleRate, 512, 8.0, settings);
        REQUIRE(reference.size() > 100);

        for (const int blockSize : {1, 32, 64, 441, 512, 2048})
        {
            const auto candidate = runInternalClock(sampleRate, blockSize, 8.0, settings);
            INFO("sample rate " << sampleRate << " block size " << blockSize);
            CHECK(compareStreams(reference, candidate) == 0);
        }
    }
}

TEST_CASE("ten minutes at 120 BPM drift by at most one sample", "[clock][scheduler]")
{
    NoteSettings settings;
    settings.rate = arpe::GridRate::Quarter;
    settings.lengthBeats = 0.5f;

    for (const auto& [sampleRate, blockSize] : {std::pair{48000.0, 441}, std::pair{44100.0, 512}})
    {
        auto rig = std::make_unique<Rig>(sampleRate);
        const auto totalSamples = static_cast<std::int64_t>(sampleRate * 600.0);
        const double samplesPerQuarter = sampleRate * 60.0 / 120.0;

        std::int64_t done = 0;
        while (done < totalSamples)
        {
            const auto size = static_cast<int>(std::min<std::int64_t>(blockSize, totalSamples - done));
            rig->process({}, false, 120.0, true, size, settings);
            done += size;
        }

        INFO("sample rate " << sampleRate);
        CHECK(std::abs(rig->lastBlock.ppqEnd * samplesPerQuarter - static_cast<double>(totalSamples)) <= 1.0);

        std::int64_t beat = 0;
        std::int64_t worst = 0;
        for (const auto& message : rig->recorded)
        {
            if (!message.isNoteOn)
                continue;
            const auto expected = std::llround(static_cast<double>(beat) * samplesPerQuarter);
            worst = std::max(worst, std::llabs(message.sample - expected));
            ++beat;
        }

        CHECK(beat == 1200);
        CHECK(worst <= 1);
    }
}

TEST_CASE("every note-on gets exactly one note-off across stops, jumps and tempo changes", "[clock][scheduler]")
{
    arpe::Random random{77};
    arpe::Random lengths{78};
    auto rig = std::make_unique<Rig>(48000.0);
    arpe::HostTransport host{true, true, 0.0, 120.0, false, 0.0, 0.0};
    bool hostSync = true;
    double sampleRate = 48000.0;
    NoteSettings settings;
    settings.noteSpread = 7;
    settings.channelSpread = 3;

    for (int blockIndex = 0; blockIndex < 100000; ++blockIndex)
    {
        const int action = random.nextInt(1000);
        if (action < 5)
            host.ppq = random.nextFloat() * 208.0 - 8.0;
        else if (action < 10)
            host.playing = !host.playing;
        else if (action < 15)
            host.bpm = 40.0 + random.nextInt(200);
        else if (action < 17)
        {
            const double rates[] = {44100.0, 48000.0, 96000.0};
            sampleRate = rates[random.nextInt(3)];
            rig->clock.prepare(sampleRate);
        }
        else if (action < 20)
        {
            host.looping = !host.looping;
            host.loopStart = random.nextInt(16);
            host.loopEnd = host.loopStart + 4 + random.nextInt(12);
        }
        else if (action < 22)
            hostSync = !hostSync;
        else if (action < 30)
            settings.rate = static_cast<arpe::GridRate>(random.nextInt(arpe::kGridRateCount));

        const int numSamples = random.nextInt(1100);
        const bool longNotes = (blockIndex / 5000) % 2 == 1;
        rig->process(host, hostSync, 100.0, true, numSamples, settings, longNotes ? &lengths : nullptr);

        if (host.playing)
        {
            host.ppq += numSamples / (sampleRate * 60.0 / host.bpm);
            if (host.looping && host.ppq >= host.loopEnd && host.loopEnd > host.loopStart)
                host.ppq = host.loopStart + (host.ppq - host.loopEnd);
        }
    }

    rig->releaseEverything();

    std::map<std::pair<int, int>, bool> sounding;
    int doubleOns = 0;
    int orphanOffs = 0;
    int ons = 0;
    int offs = 0;

    for (const auto& message : rig->recorded)
    {
        bool& isOn = sounding[{message.channel, message.note}];
        if (message.isNoteOn)
        {
            doubleOns += isOn ? 1 : 0;
            isOn = true;
            ++ons;
        }
        else
        {
            orphanOffs += isOn ? 0 : 1;
            isOn = false;
            ++offs;
        }
    }

    int hanging = 0;
    for (const auto& entry : sounding)
        hanging += entry.second ? 1 : 0;

    CHECK(ons > 2000);
    CHECK(doubleOns == 0);
    CHECK(orphanOffs == 0);
    CHECK(hanging == 0);
    CHECK(ons == offs);
    CHECK(rig->scheduler.pendingCount() == 0);
}
