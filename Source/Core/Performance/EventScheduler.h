#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "Core/Constants.h"
#include "Core/Improv/ClashChecker.h"
#include "Core/Performance/NoteTracker.h"

namespace arpe
{
struct NoteEvent
{
    double ppq;
    std::uint8_t note;
    std::uint8_t velocity;
    std::uint8_t channel;
    PartId source;
    float lengthBeats;
    std::uint8_t voice;
};

struct BlockTiming
{
    double ppqStart;
    double ppqEnd;
    double samplesPerQuarter;
    int sampleStart;
    int numSamples;
};

class EventScheduler
{
public:
    bool playNote(const NoteEvent& event, const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void finishSegment(const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept;
    bool holdNote(const NoteEvent& event, const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void releaseHeldNote(double ppq, int channel, int note, const BlockTiming& timing,
                         MidiNoteMessages& output) noexcept;
    bool startNote(int sampleOffset, int channel, int note, int velocity, PartId source,
                   MidiNoteMessages& output) noexcept;
    void stopNote(int sampleOffset, int channel, int note, MidiNoteMessages& output) noexcept;
    void setMessageBudget(std::size_t budget) noexcept;
    std::size_t copySoundingNotes(double ppq, double heldUntil, SoundingNote* output,
                                  std::size_t capacity) const noexcept;
    void forgetSoundingBefore(double ppq) noexcept;

    std::size_t pendingCount() const noexcept { return heapSize; }
    std::size_t heldCount() const noexcept { return heldNotes; }
    const NoteTracker& tracker() const noexcept { return notes; }

private:
    struct PendingOff
    {
        double ppq;
        std::uint64_t order;
        std::uint8_t channel;
        std::uint8_t note;
    };

    struct SoundingSpan
    {
        double start;
        double end;
        std::uint8_t channel;
        std::uint8_t note;
        PartId source;
    };

    static constexpr std::size_t kMaxSoundingSpans = kMaxPendingEvents + kMaxVoices;
    static constexpr double kStillHeld = std::numeric_limits<double>::infinity();

    static bool isEarlier(const PendingOff& a, const PendingOff& b) noexcept;
    static int offsetIn(const BlockTiming& timing, double ppq) noexcept;

    void flushDue(const BlockTiming& timing, double ppq, bool inclusive, MidiNoteMessages& output) noexcept;
    void releaseOldest(int sampleOffset, MidiNoteMessages& output) noexcept;
    bool hasRoomForNote(const MidiNoteMessages& output) const noexcept;
    void push(const PendingOff& pending) noexcept;
    void remember(const NoteEvent& event, double end) noexcept;
    void removeAt(std::size_t index) noexcept;
    void siftUp(std::size_t index) noexcept;
    void siftDown(std::size_t index) noexcept;

    std::array<PendingOff, kMaxPendingEvents> heap{};
    std::array<SoundingSpan, kMaxSoundingSpans> spans{};
    std::size_t spanCount = 0;
    std::size_t heapSize = 0;
    std::uint64_t nextOrder = 0;
    std::size_t heldNotes = 0;
    std::size_t directNotes = 0;
    std::size_t messageBudget = kMaxBlockMessages;
    NoteTracker notes;
};
}
