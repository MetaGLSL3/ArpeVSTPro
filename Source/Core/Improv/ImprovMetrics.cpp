#include "Core/Improv/ImprovMetrics.h"

#include <algorithm>

namespace arpe
{
namespace
{
int signOf(int value) noexcept
{
    return (value > 0) - (value < 0);
}

bool contains(const int* values, std::size_t count, int value) noexcept
{
    return std::find(values, values + count, value) != values + count;
}
}

double ImprovMetrics::rhythmicSimilarity(const int* firstTicks, std::size_t firstCount, const int* secondTicks,
                                         std::size_t secondCount) noexcept
{
    std::size_t shared = 0;
    for (std::size_t index = 0; index < firstCount; ++index)
    {
        const bool repeated = std::find(firstTicks, firstTicks + index, firstTicks[index]) != firstTicks + index;
        if (!repeated && contains(secondTicks, secondCount, firstTicks[index]))
            ++shared;
    }

    std::size_t uniqueFirst = 0;
    for (std::size_t index = 0; index < firstCount; ++index)
        uniqueFirst += std::find(firstTicks, firstTicks + index, firstTicks[index]) == firstTicks + index ? 1 : 0;
    std::size_t uniqueSecond = 0;
    for (std::size_t index = 0; index < secondCount; ++index)
        uniqueSecond += std::find(secondTicks, secondTicks + index, secondTicks[index]) == secondTicks + index ? 1 : 0;

    const std::size_t total = uniqueFirst + uniqueSecond - shared;
    return total == 0 ? 1.0 : static_cast<double>(shared) / static_cast<double>(total);
}

double ImprovMetrics::contourSimilarity(const int* firstPitches, std::size_t firstCount, const int* secondPitches,
                                        std::size_t secondCount) noexcept
{
    const std::size_t shorter = std::min(firstCount, secondCount);
    if (shorter < 2)
        return 0.0;

    std::size_t identical = 0;
    for (std::size_t index = 1; index < shorter; ++index)
        identical += signOf(firstPitches[index] - firstPitches[index - 1]) ==
                             signOf(secondPitches[index] - secondPitches[index - 1])
                         ? 1
                         : 0;
    return static_cast<double>(identical) / static_cast<double>(shorter - 1);
}
}
