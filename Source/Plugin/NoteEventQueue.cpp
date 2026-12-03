#include "Plugin/NoteEventQueue.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr int kSingleEvent = 1;
}

bool NoteEventQueue::push(const NoteVisualEvent& event) noexcept
{
    if (fifo.getFreeSpace() < kSingleEvent)
        return false;

    const auto scope = fifo.write(kSingleEvent);
    events[static_cast<std::size_t>(scope.startIndex1)] = event;
    return true;
}

int NoteEventQueue::pop(NoteVisualEvent* destination, int maximumEvents) noexcept
{
    const auto scope = fifo.read(std::max(0, std::min(maximumEvents, fifo.getNumReady())));
    std::copy_n(events.begin() + scope.startIndex1, scope.blockSize1, destination);
    std::copy_n(events.begin() + scope.startIndex2, scope.blockSize2, destination + scope.blockSize1);
    return scope.blockSize1 + scope.blockSize2;
}
}
