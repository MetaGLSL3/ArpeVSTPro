#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/FixedVector.h"

namespace arpe
{
enum class NoteSource : std::uint8_t
{
    Voices,
    Arpeggio,
    Improvisation
};

struct MidiNoteMessage
{
    int sampleOffset;
    std::uint8_t channel;
    std::uint8_t note;
    std::uint8_t velocity;
    bool isNoteOn;
    NoteSource source;
};

inline constexpr int kMaxBlockMessages = 2048;
using MidiNoteMessages = FixedVector<MidiNoteMessage, kMaxBlockMessages>;

class NoteTracker
{
public:
    static constexpr int kChannels = 16;
    static constexpr int kNotes = 128;
    static constexpr int kRetriggerMessages = 2;

    bool noteOn(int sampleOffset, int channel, int note, int velocity, NoteSource source,
                MidiNoteMessages& output) noexcept;
    void noteOff(int sampleOffset, int channel, int note, MidiNoteMessages& output) noexcept;
    void releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept;

    int referenceCount(int channel, int note) const noexcept;
    int soundingNotes() const noexcept;

private:
    static std::size_t slotOf(int channel, int note) noexcept;

    std::array<std::uint16_t, kChannels * kNotes> counts{};
    std::array<NoteSource, kChannels * kNotes> sources{};
};
}
