#include "Core/Improv/InteractionListener.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr int kHighestVelocity = 127;
constexpr int kHighestNote = 127;

bool soundsAt(const LeadNote& note, std::int64_t sample) noexcept
{
    return note.onSample <= sample && (note.held || note.offSample > sample);
}
}

bool InteractionListener::isLeadNote(int channel, int note, const ImprovSettings& settings, bool liveChords) noexcept
{
    if (settings.interaction == InteractionMode::Off)
        return false;
    if (settings.leadChannel != kAnyLeadChannel && settings.leadChannel != channel)
        return false;
    return !liveChords || note >= settings.splitNote;
}

void InteractionListener::reset() noexcept
{
    count = 0;
    oldest = 0;
}

LeadNote& InteractionListener::slot(int index) noexcept
{
    return notes[static_cast<std::size_t>((oldest + index) % kCapacity)];
}

const LeadNote& InteractionListener::at(int index) const noexcept
{
    return notes[static_cast<std::size_t>((oldest + std::clamp(index, 0, kCapacity - 1)) % kCapacity)];
}

void InteractionListener::noteOn(std::int64_t sample, double ppq, int note, int velocity) noexcept
{
    if (count == kCapacity)
    {
        oldest = (oldest + 1) % kCapacity;
        --count;
    }
    LeadNote& added = slot(count);
    added = LeadNote{};
    added.onSample = sample;
    added.offSample = sample;
    added.onPpq = ppq;
    added.offPpq = ppq;
    added.note = static_cast<std::uint8_t>(std::clamp(note, 0, kHighestNote));
    added.velocity = static_cast<std::uint8_t>(std::clamp(velocity, 1, kHighestVelocity));
    added.held = true;
    ++count;
}

void InteractionListener::noteOff(std::int64_t sample, double ppq, int note) noexcept
{
    for (int index = count - 1; index >= 0; --index)
    {
        LeadNote& candidate = slot(index);
        if (!candidate.held || candidate.note != note)
            continue;
        candidate.held = false;
        candidate.offSample = std::max(sample, candidate.onSample);
        candidate.offPpq = std::max(ppq, candidate.onPpq);
        return;
    }
}

bool InteractionListener::soundingAt(std::int64_t sample) const noexcept
{
    for (int index = 0; index < count; ++index)
        if (soundsAt(at(index), sample))
            return true;
    return false;
}

bool InteractionListener::activeWithin(std::int64_t sample, std::int64_t window) const noexcept
{
    for (int index = 0; index < count; ++index)
    {
        const LeadNote& note = at(index);
        if (note.onSample <= sample && (note.held || note.offSample > sample - window))
            return true;
    }
    return false;
}

bool InteractionListener::onsetBetween(std::int64_t after, std::int64_t until) const noexcept
{
    for (int index = count - 1; index >= 0; --index)
    {
        const std::int64_t onset = at(index).onSample;
        if (onset > after && onset <= until)
            return true;
        if (onset <= after)
            return false;
    }
    return false;
}

int InteractionListener::soundingPitches(std::int64_t sample, int* pitches, int capacity) const noexcept
{
    int found = 0;
    for (int index = 0; index < count && found < capacity; ++index)
        if (soundsAt(at(index), sample))
            pitches[found++] = at(index).note;
    return found;
}
}
