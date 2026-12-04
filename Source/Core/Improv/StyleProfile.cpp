#include "Core/Improv/PhraseStyle.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace arpe
{
namespace
{
using namespace RhythmStyleBit;

constexpr int kMinimumPhraseBars = 1;
constexpr int kMaximumPhraseBars = 8;

StyleProfile make(ImprovStyle style) noexcept
{
    StyleProfile row;
    row.style = style;
    return row;
}

StyleProfile bebopRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Bebop);
    row.pickupProbability = 0.6f;
    row.contourWeights = {0.35f, 0.05f, 0.05f, 0.3f, 0.2f, 0.05f};
    row.finalToneWeights = {0.2f, 0.5f, 0.3f};
    row.anticipationProbability = 0.25f;
    row.bandWidthMinimum = 14;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(swing | bebop);
    row.densityScale = 1.3f;
    row.chromaticFactor = 3.0f;
    row.deviceProbability = {0.45f, 0.35f, 0.2f, 0.35f, 0.2f, 0.2f, 0.0f};
    row.swing = 0.6f;
    row.ghostProbability = 0.03f;
    return row;
}

StyleProfile balladRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Ballad);
    row.pickupProbability = 0.15f;
    row.contourWeights = {0.4f, 0.05f, 0.2f, 0.2f, 0.1f, 0.05f};
    row.finalToneWeights = {0.45f, 0.35f, 0.2f};
    row.anticipationProbability = 0.1f;
    row.bandWidthMinimum = 16;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(ballad);
    row.densityScale = 0.3f;
    row.chromaticFactor = 0.5f;
    row.deviceProbability = {0.1f, 0.1f, 0.0f, 0.0f, 0.1f, 0.1f, 0.0f};
    row.articulation = ArticulationMode::Legato;
    row.dynamicRange = 0.7f;
    return row;
}

StyleProfile bluesRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Blues);
    row.pickupProbability = 0.4f;
    row.contourWeights = {0.2f, 0.1f, 0.1f, 0.4f, 0.1f, 0.1f};
    row.rhythm.allowedMask = static_cast<std::uint16_t>(swing | funk | ballad);
    row.densityScale = 0.9f;
    row.scalePreference = ScalePreference::BluesScale;
    row.blueNotes = true;
    row.chromaticFactor = 0.8f;
    row.deviceProbability = {0.1f, 0.2f, 0.0f, 0.0f, 0.0f, 0.1f, 0.6f};
    row.repeatedNotes = true;
    row.swing = 0.55f;
    row.motifBias = 0.3f;
    return row;
}

StyleProfile modalRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Modal);
    row.pickupProbability = 0.2f;
    row.contourWeights = {0.3f, 0.1f, 0.2f, 0.2f, 0.15f, 0.05f};
    row.rhythm.allowedMask = static_cast<std::uint16_t>(modal | ballad | swing);
    row.phraseLengthBias = 1;
    row.densityScale = 0.9f;
    row.chromaticFactor = 0.3f;
    row.fourthReward = 0.6f;
    row.deviceProbability = {0.05f, 0.05f, 0.0f, 0.1f, 0.3f, 0.1f, 0.0f};
    return row;
}

StyleProfile latinRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Latin);
    row.pickupProbability = 0.3f;
    row.anticipationProbability = 0.5f;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(latin);
    row.densityScale = 1.0f;
    row.chromaticFactor = 0.6f;
    row.deviceProbability = {0.15f, 0.1f, 0.0f, 0.0f, 0.15f, 0.1f, 0.0f};
    return row;
}

StyleProfile funkRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Funk);
    row.pickupProbability = 0.0f;
    row.contourWeights = {0.15f, 0.1f, 0.15f, 0.25f, 0.2f, 0.15f};
    row.bandWidthMaximum = 15;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(funk);
    row.densityScale = 2.0f;
    row.syncopationBoost = 1.0f;
    row.scalePreference = ScalePreference::MinorPentatonic;
    row.chromaticFactor = 0.5f;
    row.deviceProbability = {0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.2f};
    row.repeatedNotes = true;
    row.articulation = ArticulationMode::Staccato;
    row.ghostProbability = 0.3f;
    row.dynamicRange = 1.3f;
    return row;
}

StyleProfile popRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Pop);
    row.pickupProbability = 0.3f;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(pop);
    row.densityScale = 0.8f;
    row.scalePreference = ScalePreference::MajorPentatonic;
    row.restrictToKey = true;
    row.hardBand = true;
    row.bandWidthMinimum = 12;
    row.bandWidthMaximum = 12;
    row.chromaticFactor = 0.0f;
    row.deviceProbability = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f};
    return row;
}

StyleProfile rockRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Rock);
    row.pickupProbability = 0.2f;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(pop | modal);
    row.densityScale = 0.9f;
    row.scalePreference = ScalePreference::MinorPentatonic;
    row.chromaticFactor = 0.2f;
    row.deviceProbability = {0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f};
    row.repeatedNotes = true;
    row.dynamicRange = 1.2f;
    return row;
}

StyleProfile ambientRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Ambient);
    row.pickupProbability = 0.0f;
    row.contourWeights = {0.3f, 0.2f, 0.2f, 0.1f, 0.1f, 0.1f};
    row.anticipationProbability = 0.0f;
    row.bandWidthMinimum = 17;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(ambient);
    row.densityScale = 0.12f;
    row.scalePreference = ScalePreference::Lydian;
    row.chromaticFactor = 0.0f;
    row.deviceProbability = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    row.articulation = ArticulationMode::Legato;
    row.dynamicRange = 0.6f;
    return row;
}

StyleProfile classicalRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Classical);
    row.pickupProbability = 0.3f;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(pop | bebop);
    row.densityScale = 1.2f;
    row.scalePreference = ScalePreference::KeyScale;
    row.chromaticFactor = 0.3f;
    row.deviceProbability = {0.05f, 0.05f, 0.0f, 0.3f, 0.5f, 0.3f, 0.0f};
    return row;
}

StyleProfile cinematicRow() noexcept
{
    StyleProfile row = make(ImprovStyle::Cinematic);
    row.pickupProbability = 0.0f;
    row.contourWeights = {0.3f, 0.0f, 0.5f, 0.05f, 0.1f, 0.05f};
    row.finalToneWeights = {0.5f, 0.2f, 0.3f};
    row.bandWidthMinimum = 17;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(ballad | ambient);
    row.densityScale = 0.3f;
    row.chromaticFactor = 0.2f;
    row.deviceProbability = {0.0f, 0.0f, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f};
    row.articulation = ArticulationMode::Legato;
    row.dynamicRange = 1.3f;
    row.octaveLeaps = true;
    return row;
}

StyleProfile loFiRow() noexcept
{
    StyleProfile row = make(ImprovStyle::LoFi);
    row.pickupProbability = 0.25f;
    row.rhythm.allowedMask = static_cast<std::uint16_t>(swing | ballad | funk);
    row.phraseLengthBias = -1;
    row.densityScale = 0.6f;
    row.chromaticFactor = 0.6f;
    row.deviceProbability = {0.1f, 0.15f, 0.0f, 0.0f, 0.1f, 0.1f, 0.0f};
    row.swing = 0.55f;
    row.ghostProbability = 0.1f;
    row.dynamicRange = 0.8f;
    row.ninthReward = 0.5f;
    row.laidBackMilliseconds = 8.0f;
    return row;
}
}

StyleProfile styleProfile(ImprovStyle style) noexcept
{
    switch (style)
    {
    case ImprovStyle::Bebop:
        return bebopRow();
    case ImprovStyle::Ballad:
        return balladRow();
    case ImprovStyle::Blues:
        return bluesRow();
    case ImprovStyle::Modal:
        return modalRow();
    case ImprovStyle::Latin:
        return latinRow();
    case ImprovStyle::Funk:
        return funkRow();
    case ImprovStyle::Pop:
        return popRow();
    case ImprovStyle::Rock:
        return rockRow();
    case ImprovStyle::Ambient:
        return ambientRow();
    case ImprovStyle::Classical:
        return classicalRow();
    case ImprovStyle::Cinematic:
        return cinematicRow();
    case ImprovStyle::LoFi:
        break;
    }
    return loFiRow();
}

ImprovSettings resolveStyleDefaults(const ImprovSettings& settings, const StyleProfile& style) noexcept
{
    ImprovSettings resolved = settings;
    resolved.phraseBars = std::clamp(settings.phraseBars + style.phraseLengthBias, kMinimumPhraseBars, kMaximumPhraseBars);
    if (resolved.swing <= 0.0)
        resolved.swing = static_cast<double>(style.swing);
    if (resolved.feelMilliseconds == 0.0f)
        resolved.feelMilliseconds = style.laidBackMilliseconds;
    return resolved;
}
}
