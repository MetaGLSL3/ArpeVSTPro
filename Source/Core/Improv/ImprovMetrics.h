#pragma once

#include <cstddef>

namespace arpe
{
class ImprovMetrics
{
public:
    static double rhythmicSimilarity(const int* firstTicks, std::size_t firstCount, const int* secondTicks,
                                     std::size_t secondCount) noexcept;
    static double contourSimilarity(const int* firstPitches, std::size_t firstCount, const int* secondPitches,
                                    std::size_t secondCount) noexcept;
};
}
