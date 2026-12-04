#include "Core/Theory/Scale.h"

#include <array>
#include <cstddef>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr std::array<std::uint16_t, kScaleTypeCount> kScaleIntervalMasks{
    intervalMask({0, 2, 4, 5, 7, 9, 11}),
    intervalMask({0, 2, 3, 5, 7, 9, 10}),
    intervalMask({0, 2, 4, 5, 7, 9, 10}),
    intervalMask({0, 2, 4, 6, 7, 9, 11}),
    intervalMask({0, 2, 3, 5, 7, 8, 10}),
    intervalMask({0, 2, 3, 5, 7, 9, 11}),
    intervalMask({0, 2, 3, 5, 6, 8, 10}),
    intervalMask({0, 1, 3, 4, 6, 8, 10}),
    intervalMask({0, 2, 4, 6, 8, 10}),
    intervalMask({0, 2, 3, 5, 6, 8, 9, 11}),
    intervalMask({0, 1, 3, 4, 6, 7, 9, 10}),
    intervalMask({0, 1, 3, 5, 7, 8, 10}),
    intervalMask({0, 1, 3, 5, 6, 8, 10}),
    intervalMask({0, 2, 3, 5, 7, 8, 11}),
    intervalMask({0, 1, 4, 5, 7, 8, 10}),
    intervalMask({0, 2, 4, 6, 7, 9, 10}),
    intervalMask({0, 2, 4, 6, 8, 9, 11}),
    intervalMask({0, 2, 4, 7, 9}),
    intervalMask({0, 3, 5, 7, 10}),
    intervalMask({0, 3, 5, 6, 7, 10}),
    intervalMask({0, 2, 3, 4, 7, 9}),
    intervalMask({0, 2, 4, 5, 7, 9, 10, 11}),
    intervalMask({0, 2, 4, 5, 7, 8, 9, 11}),
    intervalMask({0, 2, 3, 4, 5, 7, 9, 10}),
};
}

std::uint16_t scaleIntervalMask(ScaleType scale) noexcept
{
    return kScaleIntervalMasks[static_cast<std::size_t>(scale)];
}
}
