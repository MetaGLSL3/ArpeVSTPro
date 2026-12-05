#include "Core/Song/Humanizer.h"

#include <algorithm>

#include "Core/Random.h"

namespace arpe
{
double Humanizer::offsetMs(std::uint64_t seed, int bar, PartId part, int tick, float humanize) noexcept
{
    const double amount = std::clamp(static_cast<double>(humanize), 0.0, 1.0);
    if (amount <= 0.0)
        return 0.0;
    const auto partAndTick = (static_cast<std::uint64_t>(part) << kPartShift) | static_cast<std::uint32_t>(tick);
    Random random{Random::mix(seed, static_cast<std::uint64_t>(bar), partAndTick)};
    const double centred = 2.0 * static_cast<double>(random.nextFloat()) - 1.0;
    return centred * kHalfSpread * amount;
}
}
