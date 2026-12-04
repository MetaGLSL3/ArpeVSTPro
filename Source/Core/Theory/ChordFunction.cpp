#include "Core/Theory/ChordFunction.h"

#include <array>

#include "Core/Theory/Note.h"
#include "Core/Theory/Scale.h"

namespace arpe
{
namespace
{
constexpr int kTonic = 0;
constexpr int kSubdominant = 5;
constexpr int kDominant = 7;
constexpr int kFlatSeventh = 10;
constexpr int kFifthDown = 7;
constexpr int kSemitoneDown = 1;
constexpr int kWholeToneUp = 10;
constexpr int kSupertonic = 2;
constexpr int kMediant = 4;
constexpr int kSubmediant = 9;
constexpr int kLeadingTone = 11;
constexpr int kMinorMediant = 3;
constexpr int kMinorSubmediant = 8;
constexpr int kBluesDominantNumerator = 1;
constexpr int kBluesDominantDenominator = 2;

constexpr std::array<std::uint8_t, kPitchClasses> kDegreeOfInterval{1, 2, 2, 3, 3, 4, 4, 5, 6, 6, 7, 7};

ChordQuality diatonicQuality(int interval, bool minorKey) noexcept
{
    if (minorKey)
    {
        if (interval == kSupertonic)
            return ChordQuality::HalfDiminished;
        if (interval == kDominant || interval == kFlatSeventh)
            return ChordQuality::Dominant7;
        if (interval == kMinorMediant || interval == kMinorSubmediant)
            return ChordQuality::Major7;
        return ChordQuality::Minor7;
    }

    if (interval == kDominant)
        return ChordQuality::Dominant7;
    if (interval == kSupertonic || interval == kMediant || interval == kSubmediant)
        return ChordQuality::Minor7;
    if (interval == kLeadingTone)
        return ChordQuality::HalfDiminished;
    return ChordQuality::Major7;
}
}
bool isDominantType(ChordQuality quality) noexcept
{
    return quality == ChordQuality::Dominant7 || quality == ChordQuality::Dominant7Flat9 ||
           quality == ChordQuality::Altered;
}

bool isMinorType(ChordQuality quality) noexcept
{
    return quality == ChordQuality::Minor || quality == ChordQuality::MinorSix || quality == ChordQuality::Minor7 ||
           quality == ChordQuality::MinorMajor7;
}

bool isMajorType(ChordQuality quality) noexcept
{
    return quality == ChordQuality::Major || quality == ChordQuality::Six || quality == ChordQuality::Major7 ||
           quality == ChordQuality::Major7Sharp11;
}

bool isTonicQuality(ChordQuality quality, bool minorKey) noexcept
{
    return minorKey ? isMinorType(quality) : isMajorType(quality);
}

std::uint16_t keyScaleMask(Key key) noexcept
{
    constexpr std::uint16_t kMajor = intervalMask({0, 2, 4, 5, 7, 9, 11});
    constexpr std::uint16_t kMinor = intervalMask({0, 2, 3, 5, 7, 8, 11});
    return transposeMask(key.minor ? kMinor : kMajor, key.root);
}

int intervalFromKey(const Chord& chord, Key key) noexcept
{
    return pitchClassOf(chord.root - key.root);
}

int degreeOfInterval(int interval) noexcept
{
    return kDegreeOfInterval[static_cast<std::size_t>(pitchClassOf(interval))];
}

bool ChordFunctionAnalyzer::isBluesLike(const Chord* chords, int count) noexcept
{
    int dominants = 0;
    for (int index = 0; index < count; ++index)
        dominants += chords[index].quality == ChordQuality::Dominant7 ? 1 : 0;
    return count > 0 && dominants * kBluesDominantDenominator >= count * kBluesDominantNumerator;
}

ChordFunction ChordFunctionAnalyzer::describe(const Chord& chord, Key key, const Chord* next,
                                              bool bluesLike) noexcept
{
    ChordFunction function;
    const int interval = intervalFromKey(chord, key);
    function.interval = static_cast<std::uint8_t>(interval);
    function.degree = static_cast<std::uint8_t>(degreeOfInterval(interval));

    if (!isDominantType(chord.quality))
        return function;

    function.bluesDominant = bluesLike && chord.quality == ChordQuality::Dominant7 &&
                             (interval == kTonic || interval == kSubdominant || interval == kDominant);

    if (next == nullptr)
        return function;

    const int toNext = pitchClassOf(chord.root - next->root);
    if (toNext == kFifthDown)
    {
        function.secondaryDominant = intervalFromKey(*next, key) != kTonic;
    }
    else if (toNext == kSemitoneDown)
    {
        function.tritoneSubstitute = true;
    }
    else if (toNext == kWholeToneUp && interval == kFlatSeventh && intervalFromKey(*next, key) == kTonic)
    {
        function.backdoorDominant = true;
    }
    return function;
}

std::optional<Chord> ChordFunctionAnalyzer::predictNext(const Chord& current, Key key) noexcept
{
    const int interval = intervalFromKey(current, key);
    const auto chordAt = [&](int rootInterval, ChordQuality quality) {
        const auto root = static_cast<std::uint8_t>(pitchClassOf(key.root + rootInterval));
        return Chord{root, root, quality};
    };

    if (isDominantType(current.quality))
    {
        if (interval == kDominant)
            return chordAt(kTonic, key.minor ? ChordQuality::Minor7 : ChordQuality::Major7);

        const int target = pitchClassOf(interval + kSubdominant);
        return chordAt(target, diatonicQuality(target, key.minor));
    }

    const bool supertonic = current.quality == ChordQuality::Minor7 || current.quality == ChordQuality::HalfDiminished;
    if (supertonic && interval == kSupertonic)
        return chordAt(kDominant, ChordQuality::Dominant7);

    return std::nullopt;
}
}
