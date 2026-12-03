#include "Core/Theory/ChordDetector.h"

#include <bit>
#include <limits>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kMinimumDistinctPitchClasses = 3;
constexpr int kMatchedWeight = 3;
constexpr int kMissingPenalty = 2;
constexpr int kExtraPenalty = 2;
constexpr int kRootInBassBonus = 1;

int countPitchClasses(unsigned mask) noexcept
{
    return std::popcount(mask & kFullPitchClassMask);
}

int scoreOf(unsigned chordMask, unsigned heldMask, bool rootInBass) noexcept
{
    const int matched = countPitchClasses(chordMask & heldMask);
    const int missing = countPitchClasses(chordMask & ~heldMask);
    const int extra = countPitchClasses(heldMask & ~chordMask);
    return kMatchedWeight * matched - kMissingPenalty * missing - kExtraPenalty * extra +
           (rootInBass ? kRootInBassBonus : 0);
}
}

std::optional<Chord> ChordDetector::detect(std::uint16_t heldPitchClassMask, int lowestNote) noexcept
{
    const unsigned heldMask = heldPitchClassMask & kFullPitchClassMask;
    if (countPitchClasses(heldMask) < kMinimumDistinctPitchClasses)
        return std::nullopt;

    const auto bass = static_cast<std::uint8_t>(pitchClassOf(lowestNote));
    std::optional<Chord> best;
    int bestScore = std::numeric_limits<int>::lowest();

    for (int root = 0; root < kPitchClasses; ++root)
    {
        for (int quality = 0; quality < kChordQualityCount; ++quality)
        {
            const Chord candidate{static_cast<std::uint8_t>(root), bass, static_cast<ChordQuality>(quality)};
            const int score = scoreOf(pitchClassMask(candidate), heldMask, root == bass);

            if (score > bestScore)
            {
                bestScore = score;
                best = candidate;
            }
        }
    }

    return best;
}
}
