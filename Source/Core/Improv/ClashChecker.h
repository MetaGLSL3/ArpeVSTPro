#pragma once

#include <cstddef>

namespace arpe
{
struct SoundingNote
{
    double ppq = 0.0;
    double length = 0.0;
    int pitch = 0;
};

class ClashChecker
{
public:
    static constexpr double kMinimumOverlapBeats = 0.25;
    static constexpr int kSemitone = 1;
    static constexpr int kFlatNinthSpan = 13;

    static bool clashes(double ppq, double length, int pitch, const SoundingNote* others,
                        std::size_t count) noexcept;
};
}
