#include "Core/Improv/ClashChecker.h"

#include <algorithm>
#include <cstdlib>

namespace arpe
{
bool ClashChecker::clashes(double ppq, double length, int pitch, const SoundingNote* others,
                           std::size_t count, PartId* source) noexcept
{
    for (std::size_t index = 0; index < count; ++index)
    {
        const SoundingNote& other = others[index];
        const double overlap = std::min(ppq + length, other.ppq + other.length) - std::max(ppq, other.ppq);
        if (overlap <= kMinimumOverlapBeats)
            continue;
        const int distance = std::abs(pitch - other.pitch);
        if (distance == kSemitone || distance == kFlatNinthSpan)
        {
            if (source != nullptr)
                *source = other.source;
            return true;
        }
    }
    return false;
}
}
