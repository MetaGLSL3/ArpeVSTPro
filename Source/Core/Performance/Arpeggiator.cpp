#include "Core/Performance/Arpeggiator.h"

#include <algorithm>
#include <cstddef>

#include "Core/Random.h"

namespace arpe
{
namespace
{
constexpr int kHighestMidiNote = 127;
constexpr int kSemitonesPerOctave = 12;
constexpr std::uint64_t kRandomNoteStream = 11;
constexpr std::uint64_t kHumanVelocityStream = 12;
constexpr int kAccentVelocity = 120;
constexpr int kPlainVelocity = 90;
constexpr int kFlatVelocity = 100;
constexpr int kRampLowVelocity = 60;
constexpr int kRampHighVelocity = 120;
constexpr int kHumanCentreVelocity = 100;
constexpr int kHumanSpread = 12;
constexpr int kAccent4Period = 4;
constexpr int kAccent3Period = 3;
constexpr int kBounceEnds = 2;

int positiveModulo(std::int64_t value, int modulus) noexcept
{
    const auto remainder = static_cast<int>(value % modulus);
    return remainder < 0 ? remainder + modulus : remainder;
}

bool keepsVoiceOrder(ArpMode mode) noexcept
{
    return mode == ArpMode::AsPlayed || mode == ArpMode::VoicePath;
}

int bounceIndex(int position, int size) noexcept
{
    return position < size ? position : 2 * (size - 1) - position;
}

int convergeIndex(int position, int size) noexcept
{
    const int pair = position / 2;
    return position % 2 == 0 ? pair : size - 1 - pair;
}
}

ArpPool Arpeggiator::buildPool(const VoiceNotes& voiceNotes, ArpMode mode, int octaves) noexcept
{
    ArpPool pool;

    if (mode == ArpMode::VoicePath)
    {
        for (const int note : voiceNotes)
            pool.push_back(note);
        return pool;
    }

    const int octaveCount = std::clamp(octaves, kMinOctaves, kMaxOctaves);
    for (int octave = 0; octave < octaveCount; ++octave)
    {
        for (const int note : voiceNotes)
        {
            const int shifted = note + octave * kSemitonesPerOctave;
            if (shifted <= kHighestMidiNote)
                pool.push_back(shifted);
        }
    }

    if (!keepsVoiceOrder(mode))
        std::sort(pool.begin(), pool.end());

    return pool;
}

int Arpeggiator::cycleLength(ArpMode mode, int poolSize) noexcept
{
    if (poolSize <= 0)
        return 0;

    switch (mode)
    {
    case ArpMode::UpDown:
    case ArpMode::DownUp:
    case ArpMode::Pedal:
        return poolSize < kBounceEnds ? poolSize : 2 * (poolSize - 1);
    default:
        return poolSize;
    }
}

int Arpeggiator::noteAt(ArpMode mode, const ArpPool& pool, std::int64_t stepIndex, std::uint64_t seed) noexcept
{
    const auto size = static_cast<int>(pool.size());
    const int cycle = cycleLength(mode, size);
    if (cycle == 0)
        return -1;

    const int position = positiveModulo(stepIndex, cycle);
    const auto at = [&pool](int index) { return pool[static_cast<std::size_t>(index)]; };

    switch (mode)
    {
    case ArpMode::Up:
    case ArpMode::AsPlayed:
    case ArpMode::VoicePath:
        return at(position);
    case ArpMode::Down:
        return at(size - 1 - position);
    case ArpMode::UpDown:
        return at(size < kBounceEnds ? 0 : bounceIndex(position, size));
    case ArpMode::DownUp:
        return at(size < kBounceEnds ? 0 : size - 1 - bounceIndex(position, size));
    case ArpMode::Converge:
        return at(convergeIndex(position, size));
    case ArpMode::Diverge:
        return at(convergeIndex(size - 1 - position, size));
    case ArpMode::Random:
    {
        const std::uint64_t mixed = Random::mix(seed, static_cast<std::uint64_t>(stepIndex), kRandomNoteStream);
        return at(static_cast<int>(mixed % static_cast<std::uint64_t>(size)));
    }
    case ArpMode::Pedal:
        if (size < kBounceEnds || position % 2 == 0)
            return at(0);
        return at(position / 2 + 1);
    }
    return at(0);
}

std::uint8_t Arpeggiator::velocityAt(VelocityPattern pattern, std::int64_t stepIndex, int cycle,
                                     std::uint64_t seed) noexcept
{
    int velocity = kFlatVelocity;

    switch (pattern)
    {
    case VelocityPattern::Flat:
        break;
    case VelocityPattern::Accent4:
        velocity = positiveModulo(stepIndex, kAccent4Period) == 0 ? kAccentVelocity : kPlainVelocity;
        break;
    case VelocityPattern::Accent3:
        velocity = positiveModulo(stepIndex, kAccent3Period) == 0 ? kAccentVelocity : kPlainVelocity;
        break;
    case VelocityPattern::RampUp:
    case VelocityPattern::RampDown:
    {
        const int span = std::max(1, cycle - 1);
        const int position = positiveModulo(stepIndex, std::max(1, cycle));
        const int rising = kRampLowVelocity + (kRampHighVelocity - kRampLowVelocity) * position / span;
        velocity = pattern == VelocityPattern::RampUp ? rising : kRampHighVelocity + kRampLowVelocity - rising;
        break;
    }
    case VelocityPattern::Human:
    {
        const std::uint64_t mixed = Random::mix(seed, static_cast<std::uint64_t>(stepIndex), kHumanVelocityStream);
        velocity = kHumanCentreVelocity + static_cast<int>(mixed % (2 * kHumanSpread + 1)) - kHumanSpread;
        break;
    }
    }

    return static_cast<std::uint8_t>(velocity);
}

int Arpeggiator::clampedRatchet(int ratchet) noexcept
{
    return std::clamp(ratchet, kMinRatchet, kMaxRatchet);
}

float Arpeggiator::clampedGate(float gate) noexcept
{
    return std::clamp(gate, kMinGate, kMaxGate);
}

std::uint8_t Arpeggiator::voiceOf(ArpMode mode, const ArpPool& pool, std::int64_t stepIndex) noexcept
{
    if (mode != ArpMode::VoicePath || pool.size() == 0)
        return 0;
    return static_cast<std::uint8_t>(positiveModulo(stepIndex, static_cast<int>(pool.size())));
}
}
