#pragma once

#include <array>
#include <string_view>

namespace arpe
{
namespace GeneralMidi
{
inline constexpr int kProgramCount = 128;
inline constexpr int kDrumKitCount = 8;
inline constexpr int kNoProgram = -1;

const std::array<std::string_view, kProgramCount>& programNames() noexcept;
const std::array<std::string_view, kDrumKitCount>& drumKitNames() noexcept;
const std::array<int, kDrumKitCount>& drumKitPrograms() noexcept;
}
}
