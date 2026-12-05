#pragma once

#include <cstddef>

#include "Core/Song/BarContext.h"
#include "Core/Song/SongPlan.h"

namespace arpe
{
class SongConductor
{
public:
    static constexpr int kMaximumComparisons = 7;

    static void index(SongPlan& plan) noexcept;
    static std::size_t sectionAt(const SongPlan& plan, int bar, int& comparisons) noexcept;
    static BarContext contextFor(const SongPlan& plan, int bar) noexcept;
    static BarContext contextFor(const SongPlan& plan, int bar, int& comparisons) noexcept;
    static BarContext neutral(int bar) noexcept;
    static double chordStartBeat(const SongPlan& plan, std::size_t chordIndex) noexcept;
};
}
