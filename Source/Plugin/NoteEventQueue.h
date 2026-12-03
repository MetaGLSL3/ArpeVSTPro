#pragma once

#include <array>
#include <cstddef>

#include <juce_core/juce_core.h>

#include "Core/Snapshot/NoteVisualEvent.h"

namespace arpe
{
class NoteEventQueue
{
public:
    static constexpr int kCapacity = 1024;

    bool push(const NoteVisualEvent& event) noexcept;
    int pop(NoteVisualEvent* destination, int maximumEvents) noexcept;
    int ready() const noexcept { return fifo.getNumReady(); }

private:
    juce::AbstractFifo fifo{kCapacity};
    std::array<NoteVisualEvent, kCapacity> events{};
};
}
