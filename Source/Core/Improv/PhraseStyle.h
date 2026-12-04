#pragma once

#include <array>
#include <cstdint>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Performance/Improviser.h"
#include "Core/Improv/RhythmVocabulary.h"

namespace arpe
{
inline constexpr int kContourCount = 6;

enum class Contour : std::uint8_t
{
    Arch,
    InvertedArch,
    Ascending,
    Descending,
    Wave,
    Plateau
};

struct PhraseStyle
{
    float pickupProbability = 0.35f;
    std::array<float, kContourCount> contourWeights{0.3f, 0.1f, 0.15f, 0.2f, 0.15f, 0.1f};
    std::array<float, 3> finalToneWeights{0.35f, 0.4f, 0.25f};
    float anticipationProbability = 0.15f;
    int bandWidthMinimum = 12;
    int bandWidthMaximum = 19;
    RhythmStyle rhythm{};

    friend bool operator==(const PhraseStyle&, const PhraseStyle&) = default;
};

struct StyleProfile : PhraseStyle
{
    ImprovStyle style = ImprovStyle::Bebop;
    float densityScale = 1.0f;
    int phraseLengthBias = 0;
    ScalePreference scalePreference = ScalePreference::ChordScale;
    bool blueNotes = false;
    bool restrictToKey = false;
    bool hardBand = false;
    float chromaticFactor = 1.0f;
    std::array<float, kMelodicDeviceCount> deviceProbability{0.3f, 0.4f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f};
    bool repeatedNotes = false;
    float swing = 0.0f;
    ArticulationMode articulation = ArticulationMode::Normal;
    float ghostProbability = 0.0f;
    float dynamicRange = 1.0f;
    float motifBias = 0.0f;
    float syncopationBoost = 0.0f;
    float fourthReward = 0.0f;
    bool octaveLeaps = false;
    float ninthReward = 0.0f;
    float laidBackMilliseconds = 0.0f;

    friend bool operator==(const StyleProfile&, const StyleProfile&) = default;
};

StyleProfile styleProfile(ImprovStyle style) noexcept;
ImprovSettings resolveStyleDefaults(const ImprovSettings& settings, const StyleProfile& style) noexcept;
}
