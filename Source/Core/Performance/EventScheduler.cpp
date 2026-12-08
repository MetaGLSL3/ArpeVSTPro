#include "Core/Performance/EventScheduler.h"

#include <algorithm>
#include <utility>

#include "Core/Performance/Grid.h"

namespace arpe
{
namespace
{
constexpr std::size_t kHeapArity = 2;
constexpr std::size_t kNewNoteReservation = 1;
}

bool EventScheduler::isEarlier(const PendingOff& a, const PendingOff& b) noexcept
{
    return a.ppq < b.ppq || (a.ppq == b.ppq && a.order < b.order);
}

int EventScheduler::offsetIn(const BlockTiming& timing, double ppq) noexcept
{
    return timing.sampleStart + Grid::sampleOffset(ppq, timing.ppqStart, timing.samplesPerQuarter, timing.numSamples);
}

bool EventScheduler::playNote(const NoteEvent& event, const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    flushDue(timing, event.ppq, true, output);

    const int offset = offsetIn(timing, event.ppq);

    if (heapSize == heap.size())
        releaseOldest(offset, output);

    if (!hasRoomForNote(output))
        return false;

    if (!notes.noteOn(offset, event.channel, event.note, event.velocity, event.source, output))
        return false;

    const double length = std::max(0.0, static_cast<double>(event.lengthBeats));
    push(PendingOff{event.ppq + length, nextOrder++, event.channel, event.note});
    if (length > 0.0)
        remember(event, event.ppq + length);
    return true;
}

bool EventScheduler::hasRoomForNote(const MidiNoteMessages& output) const noexcept
{
    const std::size_t needed =
        output.size() + NoteTracker::kRetriggerMessages + heapSize + heldNotes + directNotes + kNewNoteReservation;
    return needed <= messageBudget;
}

bool EventScheduler::holdNote(const NoteEvent& event, const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    flushDue(timing, event.ppq, true, output);

    if (!hasRoomForNote(output))
        return false;

    if (!notes.noteOn(offsetIn(timing, event.ppq), event.channel, event.note, event.velocity, event.source, output))
        return false;

    ++heldNotes;
    remember(event, kStillHeld);
    return true;
}

void EventScheduler::releaseHeldNote(double ppq, int channel, int note, const BlockTiming& timing,
                                     MidiNoteMessages& output) noexcept
{
    flushDue(timing, ppq, true, output);
    notes.noteOff(offsetIn(timing, ppq), channel, note, output);
    heldNotes = heldNotes > 0 ? heldNotes - 1 : 0;
    for (std::size_t index = 0; index < spanCount; ++index)
        if (spans[index].end == kStillHeld && spans[index].channel == channel && spans[index].note == note)
            spans[index].end = ppq;
}

bool EventScheduler::startNote(int sampleOffset, int channel, int note, int velocity, PartId source,
                               MidiNoteMessages& output) noexcept
{
    if (!hasRoomForNote(output))
        return false;
    if (!notes.noteOn(sampleOffset, channel, note, velocity, source, output))
        return false;
    ++directNotes;
    return true;
}

void EventScheduler::stopNote(int sampleOffset, int channel, int note, MidiNoteMessages& output) noexcept
{
    if (notes.referenceCount(channel, note) == 0)
        return;
    notes.noteOff(sampleOffset, channel, note, output);
    directNotes = directNotes > 0 ? directNotes - 1 : 0;
}

void EventScheduler::setMessageBudget(std::size_t budget) noexcept
{
    messageBudget = std::min<std::size_t>(budget, kMaxBlockMessages);
}

std::size_t EventScheduler::copySoundingNotes(double ppq, double heldUntil, SoundingNote* output,
                                              std::size_t capacity) const noexcept
{
    if (output == nullptr)
        return 0;

    std::size_t copied = 0;
    for (std::size_t index = 0; index < spanCount && copied < capacity; ++index)
    {
        const SoundingSpan& span = spans[index];
        const double end = span.end == kStillHeld ? heldUntil : span.end;
        if (end > ppq && end > span.start)
            output[copied++] = {span.start, end - span.start, span.note, span.source};
    }
    return copied;
}

void EventScheduler::forgetSoundingBefore(double ppq) noexcept
{
    std::size_t kept = 0;
    for (std::size_t index = 0; index < spanCount; ++index)
        if (spans[index].end > ppq)
            spans[kept++] = spans[index];
    spanCount = kept;
}

void EventScheduler::remember(const NoteEvent& event, double end) noexcept
{
    if (event.source == PartId::Improv)
        return;

    std::size_t slot = spanCount;
    if (spanCount == spans.size())
    {
        slot = 0;
        for (std::size_t index = 1; index < spanCount; ++index)
            if (spans[index].end < spans[slot].end)
                slot = index;
    }
    else
        ++spanCount;
    spans[slot] = {event.ppq, end, event.channel, event.note, event.source};
}

void EventScheduler::finishSegment(const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    flushDue(timing, timing.ppqEnd, false, output);
}

void EventScheduler::releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept
{
    heapSize = 0;
    heldNotes = 0;
    directNotes = 0;
    spanCount = 0;
    notes.releaseAll(sampleOffset, output);
}

void EventScheduler::flushDue(const BlockTiming& timing, double ppq, bool inclusive, MidiNoteMessages& output) noexcept
{
    while (heapSize > 0)
    {
        const PendingOff& earliest = heap[0];
        const bool due = inclusive ? earliest.ppq <= ppq : earliest.ppq < ppq;
        if (!due)
            return;

        notes.noteOff(offsetIn(timing, earliest.ppq), earliest.channel, earliest.note, output);
        removeAt(0);
    }
}

void EventScheduler::releaseOldest(int sampleOffset, MidiNoteMessages& output) noexcept
{
    std::size_t oldest = 0;
    for (std::size_t index = 1; index < heapSize; ++index)
        if (heap[index].order < heap[oldest].order)
            oldest = index;

    notes.noteOff(sampleOffset, heap[oldest].channel, heap[oldest].note, output);
    removeAt(oldest);
}

void EventScheduler::push(const PendingOff& pending) noexcept
{
    heap[heapSize] = pending;
    siftUp(heapSize++);
}

void EventScheduler::removeAt(std::size_t index) noexcept
{
    --heapSize;
    if (index == heapSize)
        return;

    heap[index] = heap[heapSize];
    siftUp(index);
    siftDown(index);
}

void EventScheduler::siftUp(std::size_t index) noexcept
{
    while (index > 0)
    {
        const std::size_t parent = (index - 1) / kHeapArity;
        if (!isEarlier(heap[index], heap[parent]))
            return;
        std::swap(heap[index], heap[parent]);
        index = parent;
    }
}

void EventScheduler::siftDown(std::size_t index) noexcept
{
    while (true)
    {
        const std::size_t left = kHeapArity * index + 1;
        const std::size_t right = left + 1;
        std::size_t earliest = index;

        if (left < heapSize && isEarlier(heap[left], heap[earliest]))
            earliest = left;
        if (right < heapSize && isEarlier(heap[right], heap[earliest]))
            earliest = right;
        if (earliest == index)
            return;

        std::swap(heap[index], heap[earliest]);
        index = earliest;
    }
}
}
