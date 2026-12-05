#include "Core/Song/TransitionEffects.h"

namespace arpe
{
bool TransitionEffects::inWindow(const TransitionWindow& window, double ppq) noexcept
{
    return ppq >= window.start && ppq < window.end;
}

bool TransitionEffects::isRiser(const TransitionWindow& window, double ppq) noexcept
{
    return window.kind == TransitionKind::Riser && inWindow(window, ppq);
}

bool TransitionEffects::hasDoubledRate(GridRate rate) noexcept
{
    switch (rate)
    {
    case GridRate::Quarter:
    case GridRate::QuarterTriplet:
    case GridRate::Eighth:
    case GridRate::DottedEighth:
    case GridRate::EighthTriplet:
    case GridRate::Sixteenth:
        return true;
    case GridRate::DottedSixteenth:
    case GridRate::SixteenthTriplet:
    case GridRate::ThirtySecond:
        break;
    }
    return false;
}

GridRate TransitionEffects::doubledRate(GridRate rate) noexcept
{
    switch (rate)
    {
    case GridRate::Quarter:
        return GridRate::Eighth;
    case GridRate::QuarterTriplet:
        return GridRate::EighthTriplet;
    case GridRate::Eighth:
        return GridRate::Sixteenth;
    case GridRate::DottedEighth:
        return GridRate::DottedSixteenth;
    case GridRate::EighthTriplet:
        return GridRate::SixteenthTriplet;
    case GridRate::Sixteenth:
        return GridRate::ThirtySecond;
    case GridRate::DottedSixteenth:
    case GridRate::SixteenthTriplet:
    case GridRate::ThirtySecond:
        break;
    }
    return rate;
}

ArpSettings TransitionEffects::riserSettings(const ArpSettings& base) noexcept
{
    ArpSettings settings = base;
    if (hasDoubledRate(base.rate))
        settings.rate = doubledRate(base.rate);
    else
        settings.ratchet = std::min(base.ratchet * kRiserRateFactor, Arpeggiator::kMaxRatchet);
    return settings;
}

double TransitionEffects::releasePoint(const TransitionWindow& window) noexcept
{
    return window.silentLastBeat ? window.end - kLastBeat : window.end;
}

bool TransitionEffects::allowsOnset(const TransitionWindow& window, double ppq) noexcept
{
    if (window.kind == TransitionKind::Cadence && ppq >= window.end)
        return false;
    return !(window.silentLastBeat && ppq >= releasePoint(window) && ppq < window.end);
}

bool TransitionEffects::shape(const TransitionWindow& window, double ppq, float& length) noexcept
{
    if (!allowsOnset(window, ppq))
        return false;
    const bool cuts = window.kind == TransitionKind::HardCut || window.kind == TransitionKind::StopTime ||
                      window.kind == TransitionKind::Riser || window.kind == TransitionKind::Cadence ||
                      window.silentLastBeat;
    const double release = releasePoint(window);
    if (cuts && ppq < release && ppq + length > release)
        length = static_cast<float>(release - ppq);
    return true;
}

bool TransitionEffects::shape(const TransitionWindow& window, NoteEvent& event) noexcept
{
    return shape(window, event.ppq, event.lengthBeats);
}

CompChord TransitionEffects::risingVoicing(const CompChord& voicing, int step, int high) noexcept
{
    CompChord result = voicing;
    for (int move = 0; move < step && result.size() > 0; ++move)
    {
        auto lowest = std::min_element(result.begin(), result.end());
        if (*lowest + kOctave > high)
            break;
        *lowest += kOctave;
    }
    std::sort(result.begin(), result.end());
    return result;
}

int TransitionEffects::approachPitch(int nextRootPitch) noexcept
{
    return nextRootPitch - kChromaticApproach;
}
}
