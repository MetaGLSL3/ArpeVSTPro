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

enum class ImprovSafety : std::uint8_t
{
    Strict,
    ResolvedChromatic,
    Free
};

inline constexpr int kImprovSafetyCount = 3;

enum class WrongNote : std::uint8_t
{
    None,
    OutsideChord,
    Avoid,
    AcrossChange,
    Clash,
    OutOfRange,
    Chromatic
};

inline constexpr int kWrongNoteKinds = 6;

enum class ArticulationMode : std::uint8_t
{
    Staccato,
    Normal,
    Legato
};

inline constexpr int kArticulationModeCount = 3;

enum class InteractionMode : std::uint8_t
{
    Off,
    Listen,
    CallAndResponse,
    Trade,
    Harmony
};

inline constexpr int kInteractionModeCount = 5;

enum class HarmonyInterval : std::uint8_t
{
    Third,
    Sixth
};

inline constexpr int kHarmonyIntervalCount = 2;
inline constexpr int kAnyLeadChannel = 0;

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
