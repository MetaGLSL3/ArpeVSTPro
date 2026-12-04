#pragma once

#include <array>
#include <cstdint>

#include "Core/Performance/Improviser.h"

namespace arpe
{
struct LeadNote
{
    std::int64_t onSample = 0;
    std::int64_t offSample = 0;
    double onPpq = 0.0;
    double offPpq = 0.0;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    bool held = false;
};

struct LeadEvent
{
    std::int64_t sample = 0;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    bool on = false;
};

class InteractionListener
{
public:
    static constexpr int kCapacity = 256;

    static bool isLeadNote(int channel, int note, const ImprovSettings& settings, bool liveChords) noexcept;

    void reset() noexcept;
    void noteOn(std::int64_t sample, double ppq, int note, int velocity) noexcept;
    void noteOff(std::int64_t sample, double ppq, int note) noexcept;

    int size() const noexcept { return count; }
    const LeadNote& at(int index) const noexcept;
    bool soundingAt(std::int64_t sample) const noexcept;
    bool activeWithin(std::int64_t sample, std::int64_t window) const noexcept;
    bool onsetBetween(std::int64_t after, std::int64_t until) const noexcept;
    int soundingPitches(std::int64_t sample, int* pitches, int capacity) const noexcept;

private:
    LeadNote& slot(int index) noexcept;

    std::array<LeadNote, kCapacity> notes{};
    int count = 0;
    int oldest = 0;
};
}
