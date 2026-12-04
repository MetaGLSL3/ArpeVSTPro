#include "Core/Performance/NoteStreamGuard.h"

#include <algorithm>
#include <utility>

namespace arpe
{
namespace
{
constexpr int kFirstChannel = 1;
constexpr std::uint8_t kReleaseVelocity = 0;
}

std::size_t NoteStreamGuard::slotOf(int channel, int note) noexcept
{
    return static_cast<std::size_t>((channel - kFirstChannel) * NoteTracker::kNotes + note);
}

bool NoteStreamGuard::isSounding(int channel, int note) const noexcept
{
    return sounding.test(slotOf(channel, note));
}

void NoteStreamGuard::sortFrom(MidiNoteMessages& messages, std::size_t first) noexcept
{
    const auto earlier = [](const MidiNoteMessage& a, const MidiNoteMessage& b) {
        return a.sampleOffset < b.sampleOffset;
    };
    if (std::is_sorted(messages.begin() + first, messages.end(), earlier))
        return;
    for (std::size_t index = first + 1; index < messages.size(); ++index)
        for (std::size_t position = index; position > first && earlier(messages[position], messages[position - 1]);
             --position)
            std::swap(messages[position], messages[position - 1]);
}

bool NoteStreamGuard::startedTogether(const MidiNoteMessage& message) const noexcept
{
    for (std::size_t index = ordered.size(); index > 0; --index)
    {
        const MidiNoteMessage& earlier = ordered[index - 1];
        if (earlier.sampleOffset != message.sampleOffset)
            return false;
        if (earlier.channel == message.channel && earlier.note == message.note)
            return earlier.isNoteOn;
    }
    return false;
}

bool NoteStreamGuard::resumeAtSameInstant(const MidiNoteMessage& message) noexcept
{
    std::size_t release = ordered.size();
    for (std::size_t index = ordered.size(); index > 0; --index)
    {
        const MidiNoteMessage& earlier = ordered[index - 1];
        if (earlier.sampleOffset != message.sampleOffset)
            return false;
        if (earlier.channel != message.channel || earlier.note != message.note)
            continue;
        if (release == ordered.size())
        {
            if (earlier.isNoteOn)
                return false;
            release = index - 1;
            continue;
        }
        if (!earlier.isNoteOn)
            return false;
        for (std::size_t later = release + 1; later < ordered.size(); ++later)
            ordered[later - 1] = ordered[later];
        ordered.truncate(ordered.size() - 1);
        return true;
    }
    return false;
}

void NoteStreamGuard::pass(const MidiNoteMessage& message, std::size_t room) noexcept
{
    const std::size_t slot = slotOf(message.channel, message.note);
    if (!message.isNoteOn)
    {
        if (sounding.test(slot) && ordered.push_back(message))
            sounding.reset(slot);
        return;
    }
    if (sounding.test(slot))
    {
        if (startedTogether(message))
            return;
        const MidiNoteMessage release{message.sampleOffset, message.channel, message.note, kReleaseVelocity, false,
                                      message.source};
        if (ordered.size() + NoteTracker::kRetriggerMessages > room)
            return;
        ordered.push_back(release);
    }
    if (resumeAtSameInstant(message))
    {
        sounding.set(slot);
        return;
    }
    if (ordered.size() < room && ordered.push_back(message))
        sounding.set(slot);
}

void NoteStreamGuard::apply(MidiNoteMessages& messages, std::size_t first) noexcept
{
    if (first >= messages.size())
        return;
    sortFrom(messages, first);
    ordered.clear();
    const std::size_t capacity = kMaxBlockMessages - first;
    for (std::size_t index = first; index < messages.size(); ++index)
    {
        const std::size_t stillToCome = messages.size() - index - 1;
        pass(messages[index], capacity - stillToCome);
    }

    messages.truncate(first);
    for (const auto& message : ordered)
        messages.push_back(message);
}
}
