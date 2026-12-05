#include "Core/Song/SongTypes.h"

#include <cstddef>

#include "Core/Theory/Note.h"
#include "Core/Theory/Scale.h"

namespace arpe
{
namespace
{
constexpr std::array<std::string_view, kPitchClasses> kRootNames{"C",  "C#", "D",  "D#", "E",  "F",
                                                                 "F#", "G",  "G#", "A",  "A#", "B"};

constexpr std::array<NaturalRoot, kNaturalRootCount> kNaturalRoots{{
    {"A", 9},
    {"B", 11},
    {"C", 0},
    {"D", 2},
    {"E", 4},
    {"F", 5},
    {"G", 7},
}};

constexpr std::array<ScaleType, kSongModeCount> kModeScales{ScaleType::Ionian, ScaleType::Aeolian, ScaleType::Dorian,
                                                            ScaleType::Mixolydian};

constexpr char kSharp = '#';
constexpr char kFlat = 'b';
constexpr int kThirdStep = 2;
constexpr int kFifthStep = 4;
constexpr int kSeventhStep = 6;

constexpr int kMinorThird = 3;
constexpr int kMajorThird = 4;
constexpr int kDiminishedFifth = 6;
constexpr int kPerfectFifth = 7;
constexpr int kAugmentedFifth = 8;
constexpr int kDiminishedSeventh = 9;
constexpr int kMinorSeventh = 10;
constexpr int kMajorSeventh = 11;

int wrapPitchClass(int value) noexcept
{
    return ((value % kPitchClasses) + kPitchClasses) % kPitchClasses;
}

std::optional<int> naturalPitchClass(char letter) noexcept
{
    for (const auto& natural : kNaturalRoots)
        if (natural.name.front() == letter)
            return natural.pitchClass;
    return std::nullopt;
}

std::array<int, kDiatonicDegreeCount> scaleDegrees(std::uint16_t intervalMask) noexcept
{
    std::array<int, kDiatonicDegreeCount> degrees{};
    std::size_t count = 0;
    for (int interval = 0; interval < kPitchClasses && count < degrees.size(); ++interval)
        if ((intervalMask >> interval) & 1u)
            degrees[count++] = interval;
    return degrees;
}

ChordQuality triadSeventhQuality(int third, int fifth, int seventh) noexcept
{
    if (third == kMajorThird && fifth == kPerfectFifth)
        return seventh == kMajorSeventh ? ChordQuality::Major7 : ChordQuality::Dominant7;
    if (third == kMinorThird && fifth == kPerfectFifth)
        return seventh == kMajorSeventh ? ChordQuality::MinorMajor7 : ChordQuality::Minor7;
    if (third == kMinorThird && fifth == kDiminishedFifth)
        return seventh == kDiminishedSeventh ? ChordQuality::Diminished7 : ChordQuality::HalfDiminished;
    if (third == kMajorThird && fifth == kAugmentedFifth)
        return ChordQuality::Augmented;
    return seventh == kMinorSeventh ? ChordQuality::Dominant7 : ChordQuality::Major7;
}
}

std::string_view songRootName(int root) noexcept
{
    return kRootNames[static_cast<std::size_t>(wrapPitchClass(root))];
}

std::optional<int> songRootFromName(std::string_view name) noexcept
{
    if (name.empty() || name.size() > 2)
        return std::nullopt;
    const auto natural = naturalPitchClass(name.front());
    if (!natural)
        return std::nullopt;
    if (name.size() == 1)
        return *natural;
    if (name[1] == kSharp)
        return wrapPitchClass(*natural + 1);
    if (name[1] == kFlat)
        return wrapPitchClass(*natural - 1);
    return std::nullopt;
}

std::array<NaturalRoot, kNaturalRootCount> naturalRoots() noexcept
{
    return kNaturalRoots;
}

std::uint16_t songKeyScaleMask(SongKey key) noexcept
{
    return transposeMask(scaleIntervalMask(kModeScales[static_cast<std::size_t>(key.mode)]), key.root);
}

DiatonicChords diatonicChords(SongKey key) noexcept
{
    const auto degrees = scaleDegrees(scaleIntervalMask(kModeScales[static_cast<std::size_t>(key.mode)]));
    const auto stepAbove = [&degrees](int degree, int steps) {
        const int index = degree + steps;
        const int octave = index / kDiatonicDegreeCount;
        return degrees[static_cast<std::size_t>(index % kDiatonicDegreeCount)] + octave * kPitchClasses -
               degrees[static_cast<std::size_t>(degree)];
    };
    DiatonicChords chords{};
    for (int degree = 0; degree < kDiatonicDegreeCount; ++degree)
    {
        const auto root =
            static_cast<std::uint8_t>(wrapPitchClass(key.root + degrees[static_cast<std::size_t>(degree)]));
        const auto quality = triadSeventhQuality(stepAbove(degree, kThirdStep), stepAbove(degree, kFifthStep),
                                                 stepAbove(degree, kSeventhStep));
        chords[static_cast<std::size_t>(degree)] = Chord{root, root, quality};
    }
    return chords;
}
}
