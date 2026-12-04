#pragma once

#include <bitset>
#include <cstddef>

#include "Core/Performance/NoteTracker.h"

namespace arpe
{
class NoteStreamGuard
{
public:
    void apply(MidiNoteMessages& messages, std::size_t first) noexcept;
    void reset() noexcept { sounding.reset(); }
    bool isSounding(int channel, int note) const noexcept;

private:
    static std::size_t slotOf(int channel, int note) noexcept;
    static void sortFrom(MidiNoteMessages& messages, std::size_t first) noexcept;
    void pass(const MidiNoteMessage& message, std::size_t room) noexcept;
    bool startedTogether(const MidiNoteMessage& message) const noexcept;
    bool resumeAtSameInstant(const MidiNoteMessage& message) noexcept;

    std::bitset<NoteTracker::kChannels * NoteTracker::kNotes> sounding;
    MidiNoteMessages ordered;
};
}
