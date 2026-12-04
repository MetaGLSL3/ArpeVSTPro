#pragma once

#include <array>
#include <cstdint>

#include "Core/FixedVector.h"

namespace arpe
{
inline constexpr int kMaxMotifNotes = 8;
inline constexpr int kMotifMemorySize = 4;

struct MotifNote
{
    std::int16_t tick = 0;
    std::int16_t duration = 0;
    std::int8_t step = 0;
    std::int8_t alteration = 0;
    bool free = false;

    friend bool operator==(const MotifNote&, const MotifNote&) = default;
};

struct Motif
{
    std::array<MotifNote, kMaxMotifNotes> notes{};
    std::uint8_t count = 0;
    std::int8_t shift = 0;
    std::int8_t semitoneShift = 0;

    int lengthTicks() const noexcept;
    bool push(const MotifNote& note) noexcept;

    friend bool operator==(const Motif&, const Motif&) = default;
};

enum class MotifOperation : std::uint8_t
{
    Repeat,
    DiatonicSequence,
    ChromaticSequence,
    Inversion,
    Retrograde,
    Augmentation,
    Diminution,
    DisplaceEighth,
    DisplaceBeat,
    Fragmentation,
    Extension,
    VariedEnding
};

inline constexpr int kMotifOperationCount = 12;

class MotifEngine
{
public:
    static constexpr int kEighthTicks = 6;
    static constexpr int kBeatTicks = 12;
    static constexpr int kExtensionNotes = 2;

    static Motif develop(const Motif& source, MotifOperation operation, int amount = 1) noexcept;
    static int walkScale(int anchor, int steps, std::uint16_t scaleMask) noexcept;
    static int nearestInMask(int pitch, std::uint16_t mask, int low, int high) noexcept;
    static void realize(const Motif& motif, int anchor, std::uint16_t scaleMask, int low, int high,
                        int* pitches) noexcept;
};

class MotifMemory
{
public:
    void push(const Motif& motif) noexcept;
    int size() const noexcept { return stored; }
    const Motif& recent(int age) const noexcept;
    void clear() noexcept { stored = 0; next = 0; }

private:
    std::array<Motif, kMotifMemorySize> motifs{};
    int stored = 0;
    int next = 0;
};
}
