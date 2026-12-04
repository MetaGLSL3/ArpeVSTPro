#include "Plugin/SeedHistory.h"

#include <algorithm>

namespace arpe
{
void SeedHistory::push(int seed) noexcept
{
    const auto end = seeds.begin() + count;
    const auto existing = std::find(seeds.begin(), end, seed);
    if (existing != end)
    {
        std::rotate(seeds.begin(), existing, existing + 1);
        return;
    }
    count = std::min(count + 1, kCapacity);
    std::rotate(seeds.begin(), seeds.begin() + (kCapacity - 1), seeds.end());
    seeds[0] = seed;
}

int SeedHistory::at(int index) const noexcept
{
    return seeds[static_cast<std::size_t>(std::clamp(index, 0, kCapacity - 1))];
}
}
