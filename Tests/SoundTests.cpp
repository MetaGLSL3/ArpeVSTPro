#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "AllocationGuard.h"
#include "Core/Random.h"
#include "Plugin/Sound/SoundEngine.h"
#include "PluginRig.h"

namespace
{
constexpr double kRate = 48000.0;
constexpr double kSamplesPerQuarter = 24000.0;

arpe::MidiNoteMessage noteOn(int offset, int note, int velocity = 100, arpe::PartId source = arpe::PartId::Voices,
                             int channel = 1)
{
    return {offset, static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(note),
            static_cast<std::uint8_t>(velocity), true, source};
}

arpe::MidiNoteMessage noteOff(int offset, int note, arpe::PartId source = arpe::PartId::Voices, int channel = 1)
{
    return {offset, static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(note), 0, false, source};
}

arpe::PartSettingsSet partsWith(arpe::InstrumentId instrument)
{
    arpe::PartSettingsSet parts{};
    for (auto& part : parts)
    {
        part.instrument = static_cast<int>(instrument);
        part.reverb = 0.2f;
        part.delay = 0.2f;
    }
    return parts;
}

arpe::PartSettingsSet defaultParts()
{
    arpe::PartSettingsSet parts{};
    for (std::size_t index = 0; index < parts.size(); ++index)
    {
        parts[index].instrument = static_cast<int>(arpe::kDefaultInstruments[index]);
        parts[index].reverb = 0.15f;
        parts[index].delay = 0.1f;
    }
    return parts;
}

std::unique_ptr<arpe::SoundEngine> makeEngine(const arpe::PartSettingsSet& parts)
{
    auto engine = std::make_unique<arpe::SoundEngine>();
    engine->prepare(kRate);
    engine->configure(arpe::SoundSettings{}, parts, kSamplesPerQuarter);
    return engine;
}

float peakOf(const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        peak = std::max(peak, buffer.getMagnitude(channel, 0, buffer.getNumSamples()));
    return peak;
}

int invalidSamples(const juce::AudioBuffer<float>& buffer)
{
    int invalid = 0;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const float value = buffer.getSample(channel, sample);
            invalid += std::isfinite(value) && std::abs(value) <= 1.0f ? 0 : 1;
        }
    return invalid;
}

arpe::MidiNoteMessages scriptedMessages(int totalSamples)
{
    arpe::MidiNoteMessages messages;
    constexpr int kStep = 1777;
    int index = 0;
    for (int sample = 0; sample < totalSamples; sample += kStep, ++index)
    {
        const auto part = static_cast<arpe::PartId>(index % arpe::kPartCount);
        const int note = 36 + (index * 7) % 48;
        messages.push_back(noteOn(sample, note, 60 + index % 60, part, 1 + index % arpe::kPartCount));
        messages.push_back(noteOff(std::min(totalSamples - 1, sample + kStep * 2), note, part, 1 + index % arpe::kPartCount));
    }
    std::stable_sort(messages.begin(), messages.end(),
                     [](const auto& a, const auto& b) { return a.sampleOffset < b.sampleOffset; });
    return messages;
}

std::vector<float> renderInBlocks(int blockSize, int totalSamples)
{
    auto engine = makeEngine(defaultParts());
    const auto all = scriptedMessages(totalSamples);
    std::vector<float> output;
    juce::AudioBuffer<float> buffer(2, blockSize);
    for (int start = 0; start < totalSamples; start += blockSize)
    {
        const int size = std::min(blockSize, totalSamples - start);
        buffer.setSize(2, size, false, false, true);
        arpe::MidiNoteMessages messages;
        for (const auto& message : all)
            if (message.sampleOffset >= start && message.sampleOffset < start + size)
            {
                auto shifted = message;
                shifted.sampleOffset -= start;
                messages.push_back(shifted);
            }
        engine->render(buffer, messages);
        for (int sample = 0; sample < size; ++sample)
        {
            output.push_back(buffer.getSample(0, sample));
            output.push_back(buffer.getSample(1, sample));
        }
    }
    return output;
}
}

TEST_CASE("sound engine is silent when disabled", "[sound]")
{
    auto engine = makeEngine(defaultParts());
    arpe::SoundSettings settings;
    settings.enabled = false;
    engine->configure(settings, defaultParts(), kSamplesPerQuarter);

    juce::AudioBuffer<float> buffer(2, 512);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(0, 60, 127));
    engine->render(buffer, messages);

    CHECK(peakOf(buffer) == 0.0f);
    CHECK(engine->activeVoices() == 0);
}

TEST_CASE("sound engine renders from the exact note offset", "[sound]")
{
    auto engine = makeEngine(partsWith(arpe::InstrumentId::ClassicPreview));
    juce::AudioBuffer<float> buffer(2, 512);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(300, 60));
    engine->render(buffer, messages);

    CHECK(buffer.getMagnitude(0, 0, 300) == 0.0f);
    CHECK(buffer.getMagnitude(0, 300, 212) > 0.0f);
    CHECK(buffer.getMagnitude(1, 300, 212) > 0.0f);
}

TEST_CASE("released notes fade out", "[sound]")
{
    auto engine = makeEngine(partsWith(arpe::InstrumentId::ClassicPreview));
    juce::AudioBuffer<float> buffer(2, 4800);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(0, 60));
    messages.push_back(noteOff(10, 60));
    engine->render(buffer, messages);
    CHECK(engine->isSounding(1, 60));

    messages.clear();
    for (int block = 0; block < 10; ++block)
        engine->render(buffer, messages);
    CHECK_FALSE(engine->isSounding(1, 60));
    CHECK(engine->activeVoices() == 0);
}

TEST_CASE("every instrument sounds on low, middle and high notes without exceeding full scale", "[sound]")
{
    constexpr std::array<int, 3> kNotes{36, 60, 84};
    for (int instrument = 0; instrument < arpe::kInstrumentCount; ++instrument)
    {
        const auto id = static_cast<arpe::InstrumentId>(instrument);
        INFO(arpe::kInstrumentNames[static_cast<std::size_t>(instrument)]);
        for (const int note : kNotes)
        {
            INFO("note " << note);
            auto engine = makeEngine(partsWith(id));
            juce::AudioBuffer<float> buffer(2, 9600);
            arpe::MidiNoteMessages messages;
            const int played = id == arpe::InstrumentId::DrumKit ? 38 + note % 12 : note;
            messages.push_back(noteOn(0, played, 100));
            engine->render(buffer, messages);
            CHECK(peakOf(buffer) > 0.001f);
            CHECK(invalidSamples(buffer) == 0);
        }

        auto engine = makeEngine(partsWith(id));
        arpe::SoundSettings loud;
        loud.masterGain = 2.0f;
        loud.brightness = 1.0f;
        engine->configure(loud, partsWith(id), kSamplesPerQuarter);
        juce::AudioBuffer<float> buffer(2, 960);
        arpe::MidiNoteMessages messages;
        for (int index = 0; index < arpe::SoundEngine::kVoiceCount; ++index)
            messages.push_back(noteOn(0, 30 + index, 127, static_cast<arpe::PartId>(index % arpe::kPartCount)));
        engine->render(buffer, messages);
        CHECK(engine->activeVoices() == arpe::SoundEngine::kVoiceCount);
        CHECK(invalidSamples(buffer) == 0);
        CHECK(peakOf(buffer) <= 1.0f);
    }
}

TEST_CASE("the drum kit covers kick, snare, hats, toms and cymbals", "[sound]")
{
    using arpe::DrumSound;
    CHECK(arpe::DrumVoice::soundOf(36) == DrumSound::Kick);
    CHECK(arpe::DrumVoice::soundOf(38) == DrumSound::Snare);
    CHECK(arpe::DrumVoice::soundOf(37) == DrumSound::Rim);
    CHECK(arpe::DrumVoice::soundOf(39) == DrumSound::Clap);
    CHECK(arpe::DrumVoice::soundOf(42) == DrumSound::ClosedHat);
    CHECK(arpe::DrumVoice::soundOf(46) == DrumSound::OpenHat);
    CHECK(arpe::DrumVoice::soundOf(41) == DrumSound::Tom);
    CHECK(arpe::DrumVoice::soundOf(45) == DrumSound::Tom);
    CHECK(arpe::DrumVoice::soundOf(50) == DrumSound::Tom);
    CHECK(arpe::DrumVoice::soundOf(49) == DrumSound::Crash);
    CHECK(arpe::DrumVoice::soundOf(51) == DrumSound::Ride);
}

TEST_CASE("rendering is identical for every block size", "[sound]")
{
    constexpr int kTotal = 48000;
    const auto reference = renderInBlocks(kTotal, kTotal);
    for (const int size : {1, 7, 64, 128, 255, 256, 257, 1000, 4096})
    {
        INFO("block size " << size);
        CHECK(renderInBlocks(size, kTotal) == reference);
    }
}

TEST_CASE("voice stealing prefers a releasing voice of the same part, then the oldest of the part", "[sound]")
{
    auto engine = makeEngine(partsWith(arpe::InstrumentId::WarmPad));
    juce::AudioBuffer<float> buffer(2, 2048);
    arpe::MidiNoteMessages messages;
    constexpr int kHalf = arpe::SoundEngine::kVoiceCount / 2;
    constexpr int kLater = 1000;
    for (int index = 0; index < kHalf; ++index)
        messages.push_back(noteOn(0, 20 + index, 100, arpe::PartId::Voices, 1));
    for (int index = 0; index < kHalf; ++index)
        messages.push_back(noteOn(0, 60 + index, 100, arpe::PartId::Arp, 2));
    messages.push_back(noteOff(kLater, 21, arpe::PartId::Voices, 1));
    messages.push_back(noteOff(kLater, 61, arpe::PartId::Arp, 2));
    messages.push_back(noteOn(kLater + 1, 110, 100, arpe::PartId::Arp, 2));
    engine->render(buffer, messages);

    CHECK(engine->isSounding(1, 21));
    CHECK_FALSE(engine->isSounding(2, 61));
    CHECK(engine->isSounding(2, 110));

    messages.clear();
    messages.push_back(noteOn(0, 111, 100, arpe::PartId::Arp, 2));
    messages.push_back(noteOn(0, 112, 100, arpe::PartId::Arp, 2));
    engine->render(buffer, messages);

    CHECK_FALSE(engine->isSounding(1, 21));
    CHECK_FALSE(engine->isSounding(2, 60));
    CHECK(engine->isSounding(1, 20));
    CHECK(engine->isSounding(2, 62));
    CHECK(engine->activeVoices() == arpe::SoundEngine::kVoiceCount);
}

TEST_CASE("random playing never produces NaN or infinity", "[sound]")
{
    auto engine = makeEngine(defaultParts());
    arpe::Random random{8};
    juce::AudioBuffer<float> buffer(2, 2048);
    int invalid = 0;

    for (int block = 0; block < 2000; ++block)
    {
        if (block % 500 == 0)
        {
            const double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
            engine->prepare(rates[random.nextInt(4)]);
        }
        arpe::PartSettingsSet parts = defaultParts();
        for (auto& part : parts)
        {
            part.instrument = random.nextInt(arpe::kInstrumentCount);
            part.levelDb = random.nextFloat() * 66.0f - 60.0f;
            part.panInternal = random.nextFloat() * 2.0f - 1.0f;
            part.reverb = random.nextFloat();
            part.delay = random.nextFloat();
        }
        arpe::SoundSettings settings;
        settings.brightness = random.nextFloat();
        settings.masterGain = random.nextFloat() * 2.0f;
        settings.reverbSize = random.nextFloat();
        settings.reverbLevel = random.nextFloat();
        settings.delayFeedback = random.nextFloat();
        settings.delayTime = static_cast<arpe::DelayTime>(random.nextInt(arpe::kDelayTimeCount));
        engine->configure(settings, parts, 1000.0 + random.nextFloat() * 100000.0);

        const int size = random.nextInt(2049);
        buffer.setSize(random.nextInt(2) + 1, size, false, false, true);
        arpe::MidiNoteMessages messages;
        int offset = 0;
        for (int event = random.nextInt(12); event > 0 && size > 0; --event)
        {
            offset = std::min(size - 1, offset + random.nextInt(size / 4 + 1));
            const int note = random.nextInt(128);
            const auto source = static_cast<arpe::PartId>(random.nextInt(arpe::kPartCount));
            messages.push_back(random.nextInt(3) == 0 ? noteOff(offset, note, source)
                                                      : noteOn(offset, note, 1 + random.nextInt(127), source));
        }
        if (block % 97 == 0)
            engine->releaseAll();

        engine->render(buffer, messages);
        invalid += invalidSamples(buffer);
    }

    CHECK(invalid == 0);
}

TEST_CASE("sound engine renders without allocating", "[sound][realtime]")
{
    auto engine = makeEngine(defaultParts());
    juce::AudioBuffer<float> buffer(2, 512);
    arpe::Random random{11};
    arpe::testing::AllocationGuard::resetCount();
    std::size_t allocations = 0;
    for (int block = 0; block < 2000; ++block)
    {
        arpe::MidiNoteMessages messages;
        for (int event = 0; event < 8; ++event)
        {
            const auto source = static_cast<arpe::PartId>(random.nextInt(arpe::kPartCount));
            const int note = 30 + random.nextInt(70);
            messages.push_back(event % 2 == 0 ? noteOn(event * 60, note, 100, source) : noteOff(event * 60, note, source));
        }
        const arpe::testing::AllocationGuard guard;
        engine->configure(arpe::SoundSettings{}, defaultParts(), kSamplesPerQuarter);
        engine->render(buffer, messages);
        if (block % 300 == 0)
            engine->reset();
        allocations += arpe::testing::AllocationGuard::allocations();
        arpe::testing::AllocationGuard::resetCount();
    }
    CHECK(allocations == 0);
}

TEST_CASE("all six parts with dense settings stay under 10 percent of real time", "[sound][benchmark]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr int kBlock = 128;
    constexpr double kSeconds = 10.0;
    arpetest::PluginRig rig{kBlock, kRate};
    rig.set(arpetest::Ids::improvOn, 1.0f);
    rig.set(arpetest::Ids::density, 100.0f);
    rig.set(arpetest::Ids::arpRate, 5.0f);
    rig.set(arpetest::Ids::compDensity, 100.0f);
    rig.set(arpetest::Ids::drumComplexity, 100.0f);
    rig.set(arpetest::Ids::voiceCount, 8.0f);
    for (const auto part : {arpe::PartId::Bass, arpe::PartId::Comp, arpe::PartId::Drums})
        rig.set(arpe::ParameterIds::part(part, arpe::PartField::Enabled), 1.0f);
    for (int part = 0; part < arpe::kPartCount; ++part)
        rig.set(arpe::ParameterIds::part(static_cast<arpe::PartId>(part), arpe::PartField::Delay), 30.0f);

    rig.runSeconds(1.0);
    const auto start = juce::Time::getHighResolutionTicks();
    rig.runSeconds(kSeconds);
    const double elapsed = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - start);
    const double share = elapsed / kSeconds;

    INFO("real-time share " << share * 100.0 << " %");
    CHECK(rig.peak > 0.0f);
    CHECK(share <= 0.10);
}
