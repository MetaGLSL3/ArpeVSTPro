#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

#include "Core/Random.h"
#include "Plugin/PreviewSynth.h"

namespace
{
arpe::MidiNoteMessage noteOn(int offset, int note, int velocity = 100,
                             arpe::NoteSource source = arpe::NoteSource::Voices, int channel = 1)
{
    return {offset, static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(note),
            static_cast<std::uint8_t>(velocity), true, source};
}

arpe::MidiNoteMessage noteOff(int offset, int note, int channel = 1)
{
    return {offset, static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(note), 0, false,
            arpe::NoteSource::Voices};
}

float peakOf(const juce::AudioBuffer<float>& buffer)
{
    float peak = 0.0f;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        peak = std::max(peak, buffer.getMagnitude(channel, 0, buffer.getNumSamples()));
    return peak;
}

double roughnessOf(arpe::NoteSource source)
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    synth->prepare(48000.0);
    synth->setTone(0.6f);
    juce::AudioBuffer<float> buffer(1, 4800);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(0, 48, 100, source));
    synth->render(buffer, messages);

    double difference = 0.0;
    double level = 0.0;
    const float* samples = buffer.getReadPointer(0);
    for (int sample = 2400; sample < 4800; ++sample)
    {
        difference += std::abs(samples[sample] - samples[sample - 1]);
        level += std::abs(samples[sample]);
    }
    return difference / level;
}
}

TEST_CASE("preview synth is silent when disabled", "[synth]")
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    synth->prepare(48000.0);
    synth->setEnabled(false);

    juce::AudioBuffer<float> buffer(2, 512);
    buffer.applyGain(0.0f);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(0, 60, 127));
    synth->render(buffer, messages);

    CHECK(peakOf(buffer) == 0.0f);
    CHECK(synth->activeVoices() == 0);
}

TEST_CASE("preview synth renders from the exact note offset", "[synth]")
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    synth->prepare(48000.0);
    juce::AudioBuffer<float> buffer(2, 512);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(100, 60));
    synth->render(buffer, messages);

    CHECK(buffer.getMagnitude(0, 0, 100) == 0.0f);
    CHECK(buffer.getMagnitude(0, 100, 412) > 0.0f);
    CHECK(buffer.getMagnitude(1, 100, 412) == buffer.getMagnitude(0, 100, 412));
}

TEST_CASE("released notes fade out within the release time", "[synth]")
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    synth->prepare(48000.0);
    juce::AudioBuffer<float> buffer(1, 4800);
    arpe::MidiNoteMessages messages;
    messages.push_back(noteOn(0, 60));
    messages.push_back(noteOff(10, 60));
    synth->render(buffer, messages);
    CHECK(synth->isSounding(1, 60));

    messages.clear();
    synth->render(buffer, messages);
    synth->render(buffer, messages);
    CHECK_FALSE(synth->isSounding(1, 60));
    CHECK(synth->activeVoices() == 0);
}

TEST_CASE("peak stays at or below full scale with 24 loud notes", "[synth]")
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    synth->prepare(44100.0);
    synth->setTone(1.0f);
    synth->setOutputGain(2.0f);

    juce::AudioBuffer<float> buffer(2, 4410);
    arpe::MidiNoteMessages messages;
    const arpe::NoteSource sources[] = {arpe::NoteSource::Voices, arpe::NoteSource::Arpeggio,
                                        arpe::NoteSource::Improvisation};
    for (int index = 0; index < arpe::PreviewSynth::kVoiceCount; ++index)
        messages.push_back(noteOn(0, 36 + index * 2, 127, sources[index % 3], 1 + index % 3));

    synth->render(buffer, messages);
    CHECK(synth->activeVoices() == arpe::PreviewSynth::kVoiceCount);
    CHECK(peakOf(buffer) <= 1.0f);
    CHECK(peakOf(buffer) > 0.1f);
}

TEST_CASE("voice stealing takes the oldest releasing voice, then the oldest", "[synth]")
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    synth->prepare(48000.0);
    juce::AudioBuffer<float> buffer(1, 64);
    arpe::MidiNoteMessages messages;

    for (int index = 0; index < arpe::PreviewSynth::kVoiceCount; ++index)
        messages.push_back(noteOn(0, 40 + index));
    messages.push_back(noteOff(1, 45));
    messages.push_back(noteOff(1, 50));
    messages.push_back(noteOn(2, 100));
    synth->render(buffer, messages);

    CHECK(synth->isSounding(1, 40));
    CHECK_FALSE(synth->isSounding(1, 45));
    CHECK(synth->isSounding(1, 50));
    CHECK(synth->isSounding(1, 100));

    messages.clear();
    messages.push_back(noteOn(0, 101));
    messages.push_back(noteOn(0, 102));
    synth->render(buffer, messages);

    CHECK_FALSE(synth->isSounding(1, 50));
    CHECK_FALSE(synth->isSounding(1, 40));
    CHECK(synth->isSounding(1, 41));
    CHECK(synth->activeVoices() == arpe::PreviewSynth::kVoiceCount);
}

TEST_CASE("each part has its own timbre", "[synth]")
{
    const double voices = roughnessOf(arpe::NoteSource::Voices);
    const double improv = roughnessOf(arpe::NoteSource::Improvisation);
    const double arp = roughnessOf(arpe::NoteSource::Arpeggio);

    CHECK(voices < improv);
    CHECK(improv < arp);
}

TEST_CASE("random playing never produces NaN or infinity", "[synth]")
{
    auto synth = std::make_unique<arpe::PreviewSynth>();
    arpe::Random random{8};
    juce::AudioBuffer<float> buffer(2, 2048);
    int invalid = 0;

    for (int block = 0; block < 3000; ++block)
    {
        if (block % 500 == 0)
        {
            const double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
            synth->prepare(rates[random.nextInt(4)]);
        }

        synth->setTone(random.nextFloat());
        synth->setOutputGain(random.nextFloat() * 2.0f);
        const int size = random.nextInt(2049);
        buffer.setSize(2, size, false, false, true);

        arpe::MidiNoteMessages messages;
        int offset = 0;
        for (int event = random.nextInt(12); event > 0 && size > 0; --event)
        {
            offset = std::min(size - 1, offset + random.nextInt(size / 4 + 1));
            const int note = random.nextInt(128);
            const auto source = static_cast<arpe::NoteSource>(random.nextInt(3));
            messages.push_back(random.nextInt(3) == 0 ? noteOff(offset, note)
                                                      : noteOn(offset, note, 1 + random.nextInt(127), source));
        }
        if (block % 97 == 0)
            synth->releaseAll();

        synth->render(buffer, messages);

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            const float* samples = buffer.getReadPointer(channel);
            for (int sample = 0; sample < size; ++sample)
                invalid += std::isfinite(samples[sample]) && std::abs(samples[sample]) <= 1.0f ? 0 : 1;
        }
    }

    CHECK(invalid == 0);
}
