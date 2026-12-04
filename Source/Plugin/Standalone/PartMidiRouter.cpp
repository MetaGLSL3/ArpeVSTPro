#include "Plugin/Standalone/PartMidiRouter.h"

namespace arpe
{
namespace
{
constexpr std::uint8_t kStatusMask = 0xF0;
constexpr std::uint8_t kChannelMask = 0x0F;
constexpr std::uint8_t kNoteOffStatus = 0x80;
constexpr std::uint8_t kNoteOnStatus = 0x90;
constexpr int kNoteMessageBytes = 3;
constexpr int kWorkerWaitMilliseconds = 1;
constexpr int kStopTimeoutMilliseconds = 2000;
constexpr std::array<const char*, kPartCount> kPartKeys{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
const juce::String kKeyPrefix{"midiOutput"};
const juce::String kThreadName{"Part MIDI Output"};

std::size_t heldIndex(int channel, int note) noexcept
{
    return static_cast<std::size_t>(channel * PartMidiRouter::kNotes + note);
}
}

PartMidiRouter::PartMidiRouter() : juce::Thread(kThreadName) {}

PartMidiRouter::~PartMidiRouter()
{
    stopThread(kStopTimeoutMilliseconds);
}

juce::String PartMidiRouter::settingsKey(PartId part)
{
    return kKeyPrefix + kPartKeys[indexOf(part)];
}

void PartMidiRouter::setDevice(PartId part, const juce::String& identifier)
{
    const juce::ScopedLock lock(requestLock);
    const std::size_t index = indexOf(part);
    const std::uint32_t generation = requestedGeneration[index].load() + 1;
    requests[index][generation % kRequestHistory] = {generation, identifier};
    requestedOwn[index].store(identifier.isNotEmpty(), std::memory_order_release);
    requestedGeneration[index].store(generation, std::memory_order_release);
    if (identifier.isNotEmpty() && !isThreadRunning())
        startThread(juce::Thread::Priority::high);
}

juce::String PartMidiRouter::deviceOf(PartId part) const
{
    const juce::ScopedLock lock(requestLock);
    const std::size_t index = indexOf(part);
    const std::uint32_t generation = requestedGeneration[index].load();
    return requests[index][generation % kRequestHistory].identifier;
}

void PartMidiRouter::loadFrom(const juce::PropertySet& settings)
{
    for (int part = 0; part < kPartCount; ++part)
    {
        const auto id = static_cast<PartId>(part);
        setDevice(id, settings.getValue(settingsKey(id)));
    }
}

void PartMidiRouter::saveTo(juce::PropertySet& settings) const
{
    for (int part = 0; part < kPartCount; ++part)
    {
        const auto id = static_cast<PartId>(part);
        settings.setValue(settingsKey(id), deviceOf(id));
    }
}

void PartMidiRouter::setSenderForTesting(DeviceSender newSender)
{
    const juce::ScopedLock lock(deliveryLock);
    sender = std::move(newSender);
}

void PartMidiRouter::track(Applied& state, const std::uint8_t* bytes, int size) noexcept
{
    if (size < kNoteMessageBytes)
        return;
    const auto status = static_cast<std::uint8_t>(bytes[0] & kStatusMask);
    const int channel = bytes[0] & kChannelMask;
    const int note = bytes[1] & (kNotes - 1);
    if (status == kNoteOnStatus && bytes[2] > 0)
        state.held.set(heldIndex(channel, note));
    else if (status == kNoteOffStatus || status == kNoteOnStatus)
        state.held.reset(heldIndex(channel, note));
}

bool PartMidiRouter::push(const RoutedMidiEvent& event) noexcept
{
    const auto scope = fifo.write(1);
    if (scope.blockSize1 > 0)
        events[static_cast<std::size_t>(scope.startIndex1)] = event;
    else if (scope.blockSize2 > 0)
        events[static_cast<std::size_t>(scope.startIndex2)] = event;
    else
        return false;
    return true;
}

bool PartMidiRouter::route(PartId part, const std::uint8_t* bytes, int size) noexcept
{
    Applied& state = applied[indexOf(part)];
    track(state, bytes, size);
    if (!state.own)
        return false;
    RoutedMidiEvent event;
    event.generation = state.generation;
    event.part = static_cast<std::uint8_t>(part);
    event.size = static_cast<std::uint8_t>(std::min(size, kNoteMessageBytes));
    std::copy(bytes, bytes + event.size, event.bytes.begin());
    push(event);
    return true;
}

void PartMidiRouter::releaseHeld(std::size_t part, Applied& state) noexcept
{
    for (int channel = 0; channel < kChannels; ++channel)
        for (int note = 0; note < kNotes; ++note)
            if (state.held.test(heldIndex(channel, note)))
            {
                RoutedMidiEvent event;
                event.generation = state.generation;
                event.part = static_cast<std::uint8_t>(part);
                event.size = kNoteMessageBytes;
                event.bytes = {static_cast<std::uint8_t>(kNoteOffStatus | channel), static_cast<std::uint8_t>(note),
                               0};
                push(event);
            }
}

juce::String PartMidiRouter::identifierFor(std::size_t part, std::uint32_t generation) const
{
    const juce::ScopedLock lock(requestLock);
    const Request& request = requests[part][generation % kRequestHistory];
    return request.generation == generation ? request.identifier : juce::String();
}

void PartMidiRouter::deliver(const RoutedMidiEvent& event)
{
    const std::size_t part = event.part;
    if (part >= opened.size())
        return;
    Opened& target = opened[part];
    if (target.generation != event.generation)
    {
        const auto identifier = identifierFor(part, event.generation);
        if (identifier != target.identifier || (target.device == nullptr && !sender))
        {
            target.device.reset();
            target.identifier = identifier;
            if (!sender && identifier.isNotEmpty())
                target.device = juce::MidiOutput::openDevice(identifier);
        }
        target.generation = event.generation;
    }
    const juce::MidiMessage message(event.bytes.data(), event.size);
    if (sender)
        sender(target.identifier, message);
    else if (target.device != nullptr)
        target.device->sendMessageNow(message);
}

void PartMidiRouter::drain()
{
    const juce::ScopedLock lock(deliveryLock);
    const int ready = fifo.getNumReady();
    if (ready <= 0)
        return;
    const auto scope = fifo.read(ready);
    for (int index = 0; index < scope.blockSize1; ++index)
        deliver(events[static_cast<std::size_t>(scope.startIndex1 + index)]);
    for (int index = 0; index < scope.blockSize2; ++index)
        deliver(events[static_cast<std::size_t>(scope.startIndex2 + index)]);
}

void PartMidiRouter::flush()
{
    drain();
}

void PartMidiRouter::run()
{
    while (!threadShouldExit())
    {
        drain();
        wait(kWorkerWaitMilliseconds);
    }
}
}
