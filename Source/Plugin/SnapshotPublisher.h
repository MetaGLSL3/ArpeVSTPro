#pragma once

#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Core/Snapshot/NoteVisualEvent.h"
#include "Core/TripleBuffer.h"
#include "Plugin/NoteEventQueue.h"

namespace arpe
{
class SnapshotPublisher
{
public:
    static constexpr double kMaximumExtrapolationSeconds = 0.1;

    void publish(const ChordVoiceSnapshot& snapshot) noexcept;
    bool pushNote(const NoteVisualEvent& event) noexcept { return notes.push(event); }

    bool pullForCanvas() noexcept { return canvasBuffer.pull(); }
    const ChordVoiceSnapshot& canvasSnapshot() const noexcept { return canvasBuffer.readSlot(); }
    bool pullForInterface() noexcept { return interfaceBuffer.pull(); }
    const ChordVoiceSnapshot& interfaceSnapshot() const noexcept { return interfaceBuffer.readSlot(); }
    NoteEventQueue& noteQueue() noexcept { return notes; }

    static double extrapolatedPpq(const ChordVoiceSnapshot& snapshot, double elapsedSeconds) noexcept;

private:
    TripleBuffer<ChordVoiceSnapshot> canvasBuffer;
    TripleBuffer<ChordVoiceSnapshot> interfaceBuffer;
    NoteEventQueue notes;
};
}
