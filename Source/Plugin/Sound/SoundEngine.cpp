#include "Plugin/Sound/SoundEngine.h"

#include <algorithm>
#include <cmath>

namespace arpe
{
namespace
{
constexpr float kMaximumVelocity = 127.0f;
constexpr float kDecibelsPerDecade = 20.0f;
constexpr float kDecade = 10.0f;
constexpr float kMonoMix = 0.5f;
constexpr std::uint32_t kSeedStride = 2654435761u;
constexpr int kStereoChannels = 2;

float gainOfDecibels(float decibels) noexcept
{
    return std::pow(kDecade, decibels / kDecibelsPerDecade);
}

InstrumentId instrumentAt(int index) noexcept
{
    return static_cast<InstrumentId>(std::clamp(index, 0, kInstrumentCount - 1));
}
}

void SoundEngine::prepare(double newSampleRate)
{
    if (newSampleRate > 0.0)
        sampleRate = newSampleRate;
    effects.prepare(sampleRate);
    for (Slot& slot : slots)
        slot.voice.stop();
}

void SoundEngine::configure(const SoundSettings& settings, const PartSettingsSet& parts,
                            double samplesPerQuarter) noexcept
{
    if (!settings.enabled && enabled)
        reset();
    enabled = settings.enabled;
    brightness = std::clamp(settings.brightness, 0.0f, 1.0f);
    masterGain = std::max(0.0f, settings.masterGain);
    for (std::size_t index = 0; index < mixes.size(); ++index)
    {
        const PartSettings& part = parts[index];
        const float level = gainOfDecibels(part.levelDb);
        const float pan = std::clamp(part.panInternal, -1.0f, 1.0f);
        PartMix& mix = mixes[index];
        mix.instrument = instrumentAt(part.instrument);
        mix.gains.left = level * std::min(1.0f, 1.0f - pan);
        mix.gains.right = level * std::min(1.0f, 1.0f + pan);
        mix.gains.reverb = level * std::clamp(part.reverb, 0.0f, 1.0f);
        mix.gains.delay = level * std::clamp(part.delay, 0.0f, 1.0f);
    }
    effects.configure(settings, samplesPerQuarter);
}

void SoundEngine::releaseAll() noexcept
{
    for (Slot& slot : slots)
        if (slot.held)
        {
            slot.held = false;
            slot.voice.release();
        }
}

void SoundEngine::releasePart(PartId part) noexcept
{
    for (Slot& slot : slots)
        if (slot.held && slot.part == part)
        {
            slot.held = false;
            slot.voice.release();
        }
}

void SoundEngine::reset() noexcept
{
    for (Slot& slot : slots)
    {
        slot.voice.stop();
        slot.held = false;
    }
    effects.reset();
}

int SoundEngine::activeVoices() const noexcept
{
    return static_cast<int>(
        std::count_if(slots.begin(), slots.end(), [](const Slot& slot) { return slot.voice.active(); }));
}

bool SoundEngine::isSounding(int channel, int note) const noexcept
{
    return std::any_of(slots.begin(), slots.end(), [channel, note](const Slot& slot) {
        return slot.voice.active() && slot.channel == channel && slot.note == note;
    });
}

SoundEngine::Slot& SoundEngine::slotFor(PartId part) noexcept
{
    Slot* releasingOfPart = nullptr;
    Slot* releasingAny = nullptr;
    Slot* oldestOfPart = nullptr;
    Slot* oldestAny = &slots[0];
    const auto older = [](const Slot* candidate, const Slot& slot) {
        return candidate == nullptr || slot.order < candidate->order;
    };

    for (Slot& slot : slots)
    {
        if (!slot.voice.active())
            return slot;
        const bool releasing = !slot.held || slot.voice.releasing();
        const bool samePart = slot.part == part;
        if (releasing && samePart && older(releasingOfPart, slot))
            releasingOfPart = &slot;
        if (releasing && older(releasingAny, slot))
            releasingAny = &slot;
        if (samePart && older(oldestOfPart, slot))
            oldestOfPart = &slot;
        if (slot.order < oldestAny->order)
            oldestAny = &slot;
    }

    for (Slot* choice : {releasingOfPart, releasingAny, oldestOfPart})
        if (choice != nullptr)
            return *choice;
    return *oldestAny;
}

void SoundEngine::startVoice(const MidiNoteMessage& message) noexcept
{
    Slot& slot = slotFor(message.source);
    const std::uint64_t order = nextOrder++;
    const auto seed = static_cast<std::uint32_t>(order + 1) * kSeedStride;
    slot.voice.start(mixes[indexOf(message.source)].instrument, message.note,
                     static_cast<float>(message.velocity) / kMaximumVelocity, sampleRate, brightness, seed);
    slot.part = message.source;
    slot.channel = message.channel;
    slot.note = message.note;
    slot.held = true;
    slot.order = order;
}

void SoundEngine::releaseVoice(const MidiNoteMessage& message) noexcept
{
    for (Slot& slot : slots)
        if (slot.held && slot.channel == message.channel && slot.note == message.note && slot.part == message.source)
        {
            slot.held = false;
            slot.voice.release();
        }
}

void SoundEngine::handle(const MidiNoteMessage& message) noexcept
{
    if (message.isNoteOn && message.velocity > 0)
        startVoice(message);
    else
        releaseVoice(message);
}

void SoundEngine::renderSpan(int start, int end) noexcept
{
    if (start >= end)
        return;
    const MixTargets mainTargets{left.data(), right.data(), reverbSend.data(), delaySend.data()};
    for (Slot& slot : slots)
    {
        const std::size_t part = indexOf(slot.part);
        const MixTargets targets = hasOwnOutput(part) ? MixTargets{partLeft[part].data(), partRight[part].data(),
                                                                   reverbSend.data(), delaySend.data()}
                                                      : mainTargets;
        blockPeaks[part] = std::max(blockPeaks[part], slot.voice.render(mixes[part].gains, targets, start, end));
    }
}

float SoundEngine::takeLevel(PartId part) noexcept
{
    return levels[indexOf(part)].exchange(0.0f, std::memory_order_relaxed);
}

void SoundEngine::clearSlice() noexcept
{
    left.fill(0.0f);
    right.fill(0.0f);
    reverbSend.fill(0.0f);
    delaySend.fill(0.0f);
    for (std::size_t part = 0; part < partLeft.size(); ++part)
        if (hasOwnOutput(part))
        {
            partLeft[part].fill(0.0f);
            partRight[part].fill(0.0f);
        }
}

void SoundEngine::writeSlice(juce::AudioBuffer<float>& buffer, int offset, int length) noexcept
{
    const int channels = std::min(layout.mainChannels, buffer.getNumChannels());
    for (int index = 0; index < length; ++index)
    {
        const auto sample = static_cast<std::size_t>(index);
        const float outLeft = std::tanh(left[sample] * masterGain);
        const float outRight = std::tanh(right[sample] * masterGain);
        if (channels >= kStereoChannels)
        {
            buffer.setSample(0, offset + index, outLeft);
            buffer.setSample(1, offset + index, outRight);
        }
        else if (channels == 1)
        {
            buffer.setSample(0, offset + index, (outLeft + outRight) * kMonoMix);
        }
    }
}

void SoundEngine::writeParts(juce::AudioBuffer<float>& buffer, int offset, int length) noexcept
{
    for (std::size_t part = 0; part < partLeft.size(); ++part)
    {
        const int channel = layout.partChannels[part];
        if (channel < 0 || channel + 1 >= buffer.getNumChannels())
            continue;
        for (int index = 0; index < length; ++index)
        {
            const auto sample = static_cast<std::size_t>(index);
            buffer.setSample(channel, offset + index, std::tanh(partLeft[part][sample] * masterGain));
            buffer.setSample(channel + 1, offset + index, std::tanh(partRight[part][sample] * masterGain));
        }
    }
}

void SoundEngine::render(juce::AudioBuffer<float>& buffer, const MidiNoteMessages& messages) noexcept
{
    render(buffer, messages, OutputLayout::mainOnly(buffer.getNumChannels()));
}

void SoundEngine::render(juce::AudioBuffer<float>& buffer, const MidiNoteMessages& messages,
                         const OutputLayout& outputs) noexcept
{
    const juce::ScopedNoDenormals noDenormals;
    layout = outputs;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (!enabled || buffer.getNumChannels() == 0)
        return;

    auto message = messages.begin();
    for (int sliceStart = 0; sliceStart < numSamples || message != messages.end(); sliceStart += kSliceSamples)
    {
        const int sliceEnd = std::min(numSamples, sliceStart + kSliceSamples);
        const bool lastSlice = sliceEnd >= numSamples;
        clearSlice();
        int position = sliceStart;
        while (message != messages.end() && (lastSlice || std::max(message->sampleOffset, 0) < sliceEnd))
        {
            const int offset = std::clamp(message->sampleOffset, position, sliceEnd);
            renderSpan(position - sliceStart, offset - sliceStart);
            handle(*message);
            position = offset;
            ++message;
        }
        renderSpan(position - sliceStart, sliceEnd - sliceStart);
        const int length = sliceEnd - sliceStart;
        if (length <= 0)
            break;
        effects.process(reverbSend.data(), delaySend.data(), left.data(), right.data(), length);
        writeSlice(buffer, sliceStart, length);
        writeParts(buffer, sliceStart, length);
    }
    publishLevels();
}

void SoundEngine::publishLevels() noexcept
{
    for (std::size_t part = 0; part < blockPeaks.size(); ++part)
    {
        const float peak = std::tanh(blockPeaks[part] * masterGain);
        if (peak > levels[part].load(std::memory_order_relaxed))
            levels[part].store(peak, std::memory_order_relaxed);
        blockPeaks[part] = 0.0f;
    }
}
}
