#pragma once

#include <array>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <functional>
#include <memory>

#include <juce_audio_devices/juce_audio_devices.h>

#include "Core/Parts/PartId.h"

namespace arpe
{
struct RoutedMidiEvent
{
    std::uint32_t generation = 0;
    std::uint8_t part = 0;
    std::uint8_t size = 0;
    std::array<std::uint8_t, 3> bytes{};
};

class PartMidiRouter final : private juce::Thread
{
public:
    static constexpr int kFifoCapacity = 4096;
    static constexpr int kRequestHistory = 16;
    static constexpr int kChannels = 16;
    static constexpr int kNotes = 128;
    using HeldNotes = std::bitset<kChannels * kNotes>;

    using DeviceSender = std::function<void(const juce::String& identifier, const juce::MidiMessage& message)>;

    PartMidiRouter();
    ~PartMidiRouter() override;

    void setDevice(PartId part, const juce::String& identifier);
    juce::String deviceOf(PartId part) const;
    void loadFrom(const juce::PropertySet& settings);
    void saveTo(juce::PropertySet& settings) const;
    void setSenderForTesting(DeviceSender sender);
    void flush();

    static juce::String settingsKey(PartId part);

    bool usesOwnDevice(PartId part) const noexcept { return applied[indexOf(part)].own; }
    template <typename GlobalRelease>
    void applyChanges(GlobalRelease&& releaseOnGlobal) noexcept;
    bool route(PartId part, const std::uint8_t* bytes, int size) noexcept;

private:
    struct Applied
    {
        std::uint32_t generation = 0;
        bool own = false;
        HeldNotes held;
    };

    struct Request
    {
        std::uint32_t generation = 0;
        juce::String identifier;
    };

    struct Opened
    {
        std::uint32_t generation = 0;
        juce::String identifier;
        std::unique_ptr<juce::MidiOutput> device;
    };

    void run() override;
    void drain();
    void deliver(const RoutedMidiEvent& event);
    juce::String identifierFor(std::size_t part, std::uint32_t generation) const;
    void track(Applied& state, const std::uint8_t* bytes, int size) noexcept;
    void releaseHeld(std::size_t part, Applied& state) noexcept;
    bool push(const RoutedMidiEvent& event) noexcept;

    std::array<std::atomic<std::uint32_t>, kPartCount> requestedGeneration{};
    std::array<std::atomic<bool>, kPartCount> requestedOwn{};
    std::array<Applied, kPartCount> applied{};
    std::array<std::array<Request, kRequestHistory>, kPartCount> requests{};
    std::array<Opened, kPartCount> opened{};
    juce::CriticalSection requestLock;
    juce::CriticalSection deliveryLock;
    DeviceSender sender;
    juce::AbstractFifo fifo{kFifoCapacity};
    std::array<RoutedMidiEvent, kFifoCapacity> events{};
};

template <typename GlobalRelease>
void PartMidiRouter::applyChanges(GlobalRelease&& releaseOnGlobal) noexcept
{
    for (std::size_t part = 0; part < applied.size(); ++part)
    {
        const auto generation = requestedGeneration[part].load(std::memory_order_acquire);
        Applied& state = applied[part];
        if (generation == state.generation)
            continue;
        if (state.own)
            releaseHeld(part, state);
        else
            releaseOnGlobal(static_cast<PartId>(part), state.held);
        state.held.reset();
        state.generation = generation;
        state.own = requestedOwn[part].load(std::memory_order_acquire);
    }
}
}
