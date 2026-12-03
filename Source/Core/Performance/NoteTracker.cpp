#include "Core/Performance/NoteTracker.h"

#include <cstddef>

namespace arpe
{
namespace
{
constexpr std::uint8_t kReleaseVelocity = 0;
constexpr int kFirstChannel = 1;

MidiNoteMessage messageOf(int sampleOffset, int channel, int note, int velocity, bool isNoteOn,
                          NoteSource source) noexcept
{
    return {sampleOffset, static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(note),
            static_cast<std::uint8_t>(velocity), isNoteOn, source};
}
}

std::size_t NoteTracker::slotOf(int channel, int note) noexcept
{
    return static_cast<std::size_t>((channel - kFirstChannel) * kNotes + note);
}

bool NoteTracker::noteOn(int sampleOffset, int channel, int note, int velocity, NoteSource source,
                         MidiNoteMessages& output) noexcept
{
    if (output.size() + kRetriggerMessages > kMaxBlockMessages)
        return false;

    const std::size_t slot = slotOf(channel, note);

    if (counts[slot] > 0)
        output.push_back(messageOf(sampleOffset, channel, note, kReleaseVelocity, false, sources[slot]));

    output.push_back(messageOf(sampleOffset, channel, note, velocity, true, source));
    ++counts[slot];
    sources[slot] = source;
    return true;
}

void NoteTracker::noteOff(int sampleOffset, int channel, int note, MidiNoteMessages& output) noexcept
{
    const std::size_t slot = slotOf(channel, note);
    if (counts[slot] == 0)
        return;

    --counts[slot];
    if (counts[slot] == 0)
        output.push_back(messageOf(sampleOffset, channel, note, kReleaseVelocity, false, sources[slot]));
}

void NoteTracker::releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept
{
    for (int channel = kFirstChannel; channel < kFirstChannel + kChannels; ++channel)
    {
        for (int note = 0; note < kNotes; ++note)
        {
            const std::size_t slot = slotOf(channel, note);
            if (counts[slot] == 0)
                continue;

            counts[slot] = 0;
            output.push_back(messageOf(sampleOffset, channel, note, kReleaseVelocity, false, sources[slot]));
        }
    }
}

int NoteTracker::referenceCount(int channel, int note) const noexcept
{
    return counts[slotOf(channel, note)];
}

int NoteTracker::soundingNotes() const noexcept
{
    int sounding = 0;
    for (const auto count : counts)
        sounding += count > 0 ? 1 : 0;
    return sounding;
}
}
