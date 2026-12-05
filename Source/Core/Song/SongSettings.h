#pragma once

#include <cstdint>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Song/SongTypes.h"

namespace arpe
{
enum class SongSource : std::uint8_t
{
    StyleTemplate,
    MyProgression
};

inline constexpr int kSongSourceCount = 2;

enum class SongForm : std::uint8_t
{
    VerseChorus,
    VerseChorusBridge,
    Aaba,
    TwelveBarBlues,
    Custom
};

inline constexpr int kSongFormCount = 5;

enum class SongLengthUnit : std::uint8_t
{
    Time,
    Bars
};

inline constexpr int kSongLengthUnitCount = 2;

enum class SongEnd : std::uint8_t
{
    Stop,
    Loop,
    HoldLastChord
};

inline constexpr int kSongEndCount = 3;

struct SongSettings
{
    static constexpr int kMinimumSeconds = 30;
    static constexpr int kMaximumSeconds = 1200;
    static constexpr int kMinimumBarsTarget = 8;
    static constexpr int kMaximumBarsTarget = 1024;
    static constexpr int kMaximumVerses = 8;
    static constexpr int kMaximumChoruses = 8;
    static constexpr int kMaximumBridges = 2;
    static constexpr int kMaximumSolos = 2;
    static constexpr std::uint32_t kMaximumSeed = 2147483647u;

    bool on = false;
    SongSource source = SongSource::StyleTemplate;
    ImprovStyle style = ImprovStyle::Pop;
    SongKey key{0, SongMode::Major};
    SongForm form = SongForm::VerseChorusBridge;
    SongLengthUnit lengthUnit = SongLengthUnit::Time;
    int seconds = 180;
    int barsTarget = 96;
    bool fit = true;
    int introBars = 4;
    int verses = 2;
    int verseBars = 8;
    bool preChorus = false;
    int preChorusBars = 4;
    int choruses = 3;
    int chorusBars = 8;
    int bridges = 1;
    int bridgeBars = 8;
    int solos = 1;
    int soloBars = 8;
    bool breakdown = false;
    int breakdownBars = 8;
    int outroBars = 4;
    SongEnd end = SongEnd::Stop;
    std::uint32_t seed = 1;
    bool seedLock = true;

    friend bool operator==(const SongSettings&, const SongSettings&) = default;
};

int sectionCount(const SongSettings& settings, SectionType type) noexcept;
int sectionBars(const SongSettings& settings, SectionType type) noexcept;
}
