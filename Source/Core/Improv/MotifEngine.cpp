#include "Core/Improv/MotifEngine.h"

#include <algorithm>
#include <cstdlib>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kOctave = 12;
constexpr int kHighestNote = 127;

bool inMask(std::uint16_t mask, int pitch) noexcept
{
    return (mask >> pitchClassOf(pitch) & 1u) != 0;
}
}

int Motif::lengthTicks() const noexcept
{
    int length = 0;
    for (int index = 0; index < count; ++index)
        length = std::max<int>(length, notes[static_cast<std::size_t>(index)].tick +
                                           notes[static_cast<std::size_t>(index)].duration);
    return length;
}

bool Motif::push(const MotifNote& note) noexcept
{
    if (count >= kMaxMotifNotes)
        return false;
    notes[count++] = note;
    return true;
}

Motif MotifEngine::develop(const Motif& source, MotifOperation operation, int amount) noexcept
{
    Motif result = source;
    const int count = source.count;

    switch (operation)
    {
    case MotifOperation::Repeat:
        break;
    case MotifOperation::DiatonicSequence:
        result.shift = static_cast<std::int8_t>(source.shift + amount);
        break;
    case MotifOperation::ChromaticSequence:
        result.semitoneShift = static_cast<std::int8_t>(source.semitoneShift + amount);
        break;
    case MotifOperation::Inversion:
        for (int index = 0; index < count; ++index)
        {
            auto& note = result.notes[static_cast<std::size_t>(index)];
            note.step = static_cast<std::int8_t>(-note.step);
            note.alteration = static_cast<std::int8_t>(-note.alteration);
        }
        break;
    case MotifOperation::Retrograde:
        if (count > 0)
        {
            const MotifNote& last = source.notes[static_cast<std::size_t>(count) - 1];
            for (int index = 0; index < count; ++index)
            {
                const MotifNote& from = source.notes[static_cast<std::size_t>(count - 1 - index)];
                auto& note = result.notes[static_cast<std::size_t>(index)];
                note.step = static_cast<std::int8_t>(from.step - last.step);
                note.alteration = from.alteration;
                note.free = from.free;
            }
            result.shift = static_cast<std::int8_t>(source.shift + last.step);
        }
        break;
    case MotifOperation::Augmentation:
        for (int index = 0; index < count; ++index)
        {
            auto& note = result.notes[static_cast<std::size_t>(index)];
            note.tick = static_cast<std::int16_t>(note.tick * 2);
            note.duration = static_cast<std::int16_t>(note.duration * 2);
        }
        break;
    case MotifOperation::Diminution:
        for (int index = 0; index < count; ++index)
        {
            auto& note = result.notes[static_cast<std::size_t>(index)];
            note.tick = static_cast<std::int16_t>(note.tick / 2);
            note.duration = static_cast<std::int16_t>(std::max(1, note.duration / 2));
        }
        break;
    case MotifOperation::DisplaceEighth:
    case MotifOperation::DisplaceBeat:
        for (int index = 0; index < count; ++index)
            result.notes[static_cast<std::size_t>(index)].tick = static_cast<std::int16_t>(
                result.notes[static_cast<std::size_t>(index)].tick +
                (operation == MotifOperation::DisplaceEighth ? kEighthTicks : kBeatTicks));
        break;
    case MotifOperation::Fragmentation:
        if (count >= 2)
        {
            const int half = std::min((count + 1) / 2, kMaxMotifNotes / 2);
            result.count = static_cast<std::uint8_t>(half);
            const MotifNote& tail = source.notes[static_cast<std::size_t>(half) - 1];
            const int offset = tail.tick + tail.duration - source.notes[0].tick;
            for (int index = 0; index < half; ++index)
            {
                MotifNote copy = source.notes[static_cast<std::size_t>(index)];
                copy.tick = static_cast<std::int16_t>(copy.tick + offset);
                result.push(copy);
            }
        }
        break;
    case MotifOperation::Extension:
        if (count > 0)
        {
            const MotifNote& last = source.notes[static_cast<std::size_t>(count) - 1];
            int tick = last.tick + last.duration;
            for (int index = 0; index < kExtensionNotes; ++index)
            {
                MotifNote added;
                added.tick = static_cast<std::int16_t>(tick);
                added.duration = last.duration;
                added.free = true;
                if (!result.push(added))
                    break;
                tick += last.duration;
            }
        }
        break;
    case MotifOperation::VariedEnding:
        if (count > 0)
        {
            auto& last = result.notes[static_cast<std::size_t>(count) - 1];
            last.step = static_cast<std::int8_t>(last.step - 1);
            last.alteration = 0;
        }
        break;
    }
    return result;
}

int MotifEngine::walkScale(int anchor, int steps, std::uint16_t scaleMask) noexcept
{
    if (scaleMask == 0)
        return anchor + steps;

    int pitch = anchor;
    const int direction = steps < 0 ? -1 : 1;
    for (int remaining = std::abs(steps); remaining > 0; --remaining)
    {
        do
        {
            pitch += direction;
        } while (pitch > 0 && pitch < kHighestNote && !inMask(scaleMask, pitch));
    }
    return pitch;
}

int MotifEngine::nearestInMask(int pitch, std::uint16_t mask, int low, int high) noexcept
{
    int best = -1;
    for (int candidate = low; candidate <= high; ++candidate)
    {
        if (!inMask(mask, candidate))
            continue;
        if (best < 0 || std::abs(candidate - pitch) < std::abs(best - pitch))
            best = candidate;
    }
    return best;
}

void MotifEngine::realize(const Motif& motif, int anchor, std::uint16_t scaleMask, int low, int high,
                          int* pitches) noexcept
{
    const int base = scaleMask != 0 ? nearestInMask(anchor, scaleMask, 0, kHighestNote) : anchor;
    for (int index = 0; index < motif.count; ++index)
    {
        const MotifNote& note = motif.notes[static_cast<std::size_t>(index)];
        int pitch = walkScale(base < 0 ? anchor : base, note.step + motif.shift, scaleMask) + note.alteration +
                    motif.semitoneShift;
        while (pitch > high)
            pitch -= kOctave;
        while (pitch < low)
            pitch += kOctave;
        pitches[index] = std::clamp(pitch, low, high);
    }
}

void MotifMemory::push(const Motif& motif) noexcept
{
    motifs[static_cast<std::size_t>(next)] = motif;
    next = (next + 1) % kMotifMemorySize;
    stored = std::min(stored + 1, kMotifMemorySize);
}

const Motif& MotifMemory::recent(int age) const noexcept
{
    const int index = (next - 1 - std::clamp(age, 0, kMotifMemorySize - 1) + 2 * kMotifMemorySize) % kMotifMemorySize;
    return motifs[static_cast<std::size_t>(index)];
}
}
