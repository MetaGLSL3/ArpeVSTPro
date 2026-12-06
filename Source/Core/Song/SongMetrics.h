#pragma once

#include <cstdint>

#include "Core/Song/SongPlan.h"

namespace arpe
{
struct SongMetricReport
{
    bool structure = true;
    bool harmony = true;
    bool sync = true;
    bool drums = true;
    bool improvisation = true;
    bool dynamics = true;
    bool introOutro = true;
    int firstFailureBar = -1;
};

class SongMetrics
{
public:
    static SongMetricReport analyse(const SongPlan& plan) noexcept;
};
}
