#pragma once

#include <cstdint>
#include <optional>

#include "Core/Theory/Chord.h"
#include "Core/Theory/HarmonicAnalysis.h"

namespace arpe
{
bool isDominantType(ChordQuality quality) noexcept;
bool isMinorType(ChordQuality quality) noexcept;
bool isMajorType(ChordQuality quality) noexcept;
bool isTonicQuality(ChordQuality quality, bool minorKey) noexcept;
std::uint16_t keyScaleMask(Key key) noexcept;
int intervalFromKey(const Chord& chord, Key key) noexcept;
int degreeOfInterval(int interval) noexcept;

class ChordFunctionAnalyzer
{
public:
    static ChordFunction describe(const Chord& chord, Key key, const Chord* next, bool bluesLike) noexcept;
    static bool isBluesLike(const Chord* chords, int count) noexcept;
    static std::optional<Chord> predictNext(const Chord& current, Key key) noexcept;
};
}
