#pragma once

#include <cstdint>

namespace arpe
{
enum class ImprovStyle : std::uint8_t
{
    Bebop,
    Ballad,
    Blues,
    Modal,
    Latin,
    Funk,
    Pop,
    Rock,
    Ambient,
    Classical,
    Cinematic,
    LoFi
};

inline constexpr int kImprovStyleCount = 12;

enum class ArticulationMode : std::uint8_t
{
    Staccato,
    Normal,
    Legato
};

inline constexpr int kArticulationModeCount = 3;

enum class MelodicDevice : std::uint8_t
{
    Enclosure,
    ChromaticApproach,
    DoubleChromatic,
    BebopRun,
    Arpeggio,
    NeighbourTurn,
    BluesLick
};

inline constexpr int kMelodicDeviceCount = 7;

enum class ScalePreference : std::uint8_t
{
    ChordScale,
    MinorPentatonic,
    MajorPentatonic,
    BluesScale,
    KeyScale,
    Lydian
};
}
