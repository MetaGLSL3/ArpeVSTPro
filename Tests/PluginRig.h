#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"

namespace arpetest
{
namespace Ids = arpe::ParameterIds;

struct MidiEvent
{
    std::int64_t sample;
    bool isNoteOn;
    int channel;
    int note;
    int velocity;
};

using NoteKey = std::pair<int, int>;

class ScopedWrapperType
{
public:
    explicit ScopedWrapperType(juce::AudioProcessor::WrapperType type)
    {
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = type;
        juce::AudioProcessor::setTypeOfNextNewPlugin(type);
    }

    ~ScopedWrapperType()
    {
        juce::PluginHostType::jucePlugInClientCurrentWrapperType = juce::AudioProcessor::wrapperType_Undefined;
        juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
    }

    ScopedWrapperType(const ScopedWrapperType&) = delete;
    ScopedWrapperType& operator=(const ScopedWrapperType&) = delete;
};

class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    juce::Optional<PositionInfo> position;
};

class PluginRig
{
public:
    explicit PluginRig(int preparedBlockSize = 512, double rate = 48000.0)
        : sampleRate(rate), blockSize(preparedBlockSize)
    {
        processor->prepareToPlay(sampleRate, blockSize);
        midi.ensureSize(arpe::PluginProcessor::kMidiReservationBytes);
        set(Ids::play, 1.0f);
        set(Ids::synthOn, 1.0f);
    }

    void set(const juce::String& identifier, float value)
    {
        auto* parameter = processor->parameters().getParameter(identifier);
        REQUIRE(parameter != nullptr);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }

    void onlyPart(const char* part)
    {
        set(Ids::voicesOn, part == Ids::voicesOn ? 1.0f : 0.0f);
        set(Ids::arpOn, part == Ids::arpOn ? 1.0f : 0.0f);
        set(Ids::improvOn, part == Ids::improvOn ? 1.0f : 0.0f);
    }

    void process(int numSamples, bool bypassed = false)
    {
        audio.setSize(2, numSamples, false, false, true);
        midi.clear();
        for (const auto& [sample, message] : scheduledInput)
            if (sample >= position && sample < position + numSamples)
                midi.addEvent(message, static_cast<int>(sample - position));
        if (bypassed)
            processor->processBlockBypassed(audio, midi);
        else
            processor->processBlock(audio, midi);

        if (numSamples > 0)
            peak = std::max(peak, audio.getMagnitude(0, numSamples));

        lastBlockStart = position;
        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();
            if (message.isNoteOnOrOff())
                events.push_back({position + metadata.samplePosition, message.isNoteOn(), message.getChannel(),
                                  message.getNoteNumber(), message.getVelocity()});
        }
        position += numSamples;
    }

    void runSeconds(double seconds, int size = 0)
    {
        const int step = size > 0 ? size : blockSize;
        const auto total = static_cast<std::int64_t>(seconds * sampleRate);
        for (std::int64_t done = 0; done < total; done += step)
            process(static_cast<int>(std::min<std::int64_t>(step, total - done)));
    }

    std::set<NoteKey> sounding(std::int64_t beforeSample) const
    {
        std::map<NoteKey, int> counts;
        for (const auto& event : events)
        {
            if (event.sample >= beforeSample)
                break;
            counts[{event.channel, event.note}] += event.isNoteOn ? 1 : -1;
        }

        std::set<NoteKey> notes;
        for (const auto& [key, count] : counts)
            if (count > 0)
                notes.insert(key);
        return notes;
    }

    std::set<NoteKey> releasedAt(std::int64_t sample) const
    {
        std::set<NoteKey> notes;
        for (const auto& event : events)
            if (event.sample == sample && !event.isNoteOn)
                notes.insert({event.channel, event.note});
        return notes;
    }

    std::set<int> noteOnChannels() const
    {
        std::set<int> channels;
        for (const auto& event : events)
            if (event.isNoteOn)
                channels.insert(event.channel);
        return channels;
    }

    int noteOnCount() const
    {
        return static_cast<int>(
            std::count_if(events.begin(), events.end(), [](const MidiEvent& event) { return event.isNoteOn; }));
    }

    double sampleRate;
    int blockSize;
    std::unique_ptr<arpe::PluginProcessor> processor = std::make_unique<arpe::PluginProcessor>();
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer midi;
    std::vector<MidiEvent> events;
    std::vector<std::pair<std::int64_t, juce::MidiMessage>> scheduledInput;
    std::int64_t position = 0;
    std::int64_t lastBlockStart = 0;
    float peak = 0.0f;
};
}
