#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "Core/Theory/Chord.h"

namespace arpe
{
enum class SectionType : std::uint8_t
{
    Intro,
    Verse,
    PreChorus,
    Chorus,
    Bridge,
    Solo,
    Breakdown,
    Outro
};

inline constexpr int kSectionTypeCount = 8;

enum class SongMode : std::uint8_t
{
    Major,
    Minor,
    Dorian,
    Mixolydian
};

inline constexpr int kSongModeCount = 4;

enum class TransitionKind : std::uint8_t
{
    None,
    HardCut,
    SnareBuild,
    DrumFill,
    StopTime,
    Riser,
    Pickup,
    Cadence
};

struct SongKey
{
    std::uint8_t root;
    SongMode mode;

    friend bool operator==(const SongKey&, const SongKey&) = default;
};

struct SongSection
{
    SectionType type;
    std::uint16_t bars;
    std::uint8_t repeatIndex;
    float intensityStart;
    float intensityEnd;
    TransitionKind transitionOut;
    std::int8_t keyShift;
};

struct NaturalRoot
{
    std::string_view name;
    std::uint8_t pitchClass;
};

inline constexpr int kNaturalRootCount = 7;
inline constexpr int kDiatonicDegreeCount = 7;

using DiatonicChords = std::array<Chord, kDiatonicDegreeCount>;

std::string_view songRootName(int root) noexcept;
std::optional<int> songRootFromName(std::string_view name) noexcept;
std::array<NaturalRoot, kNaturalRootCount> naturalRoots() noexcept;
std::uint16_t songKeyScaleMask(SongKey key) noexcept;
DiatonicChords diatonicChords(SongKey key) noexcept;
}
