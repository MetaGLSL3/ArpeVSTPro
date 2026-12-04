#pragma once

#include <cstddef>
#include <cstdint>

namespace arpe
{
enum class PartId : std::uint8_t
{
    Voices,
    Arp,
    Improv,
    Bass,
    Comp,
    Drums
};

inline constexpr int kPartCount = 6;

constexpr std::size_t indexOf(PartId part) noexcept
{
    return static_cast<std::size_t>(part);
}
}
