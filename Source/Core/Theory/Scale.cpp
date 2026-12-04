#include "Core/Theory/Scale.h"

#include <array>
#include <cctype>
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

constexpr std::array<std::string_view, kScaleTypeCount> kScaleNames{
    "ionian",
    "dorian",
    "mixolydian",
    "lydian",
    "aeolian",
    "melodicMinor",
    "locrianNatural2",
    "altered",
    "wholeTone",
    "wholeHalf",
    "halfWhole",
    "phrygian",
    "locrian",
    "harmonicMinor",
    "phrygianDominant",
    "lydianDominant",
    "lydianAugmented",
    "majorPentatonic",
    "minorPentatonic",
    "blues",
    "majorBlues",
    "bebopDominant",
    "bebopMajor",
    "bebopDorian",
};

bool sameLetters(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
        return false;
    for (std::size_t index = 0; index < a.size(); ++index)
        if (std::tolower(static_cast<unsigned char>(a[index])) != std::tolower(static_cast<unsigned char>(b[index])))
            return false;
    return true;
}
}

std::uint16_t scaleIntervalMask(ScaleType scale) noexcept
{
    return kScaleIntervalMasks[static_cast<std::size_t>(scale)];
}

std::string_view scaleName(ScaleType scale) noexcept
{
    return kScaleNames[static_cast<std::size_t>(scale)];
}

std::optional<ScaleType> scaleFromName(std::string_view name) noexcept
{
    for (std::size_t index = 0; index < kScaleNames.size(); ++index)
        if (sameLetters(kScaleNames[index], name))
            return static_cast<ScaleType>(index);
    return std::nullopt;
}
}
