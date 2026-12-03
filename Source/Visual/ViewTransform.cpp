#include "Visual/ViewTransform.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr float kAheadFraction = 1.0f - ViewTransform::kPlayheadFraction;
constexpr float kMinimumPitchSpan = 1.0f;

float interpolate(float from, float to, double amount) noexcept
{
    return from + (to - from) * static_cast<float>(amount);
}
}

ViewTransform::ViewTransform(float width, float height, double playhead, float pitchLow, float pitchHigh) noexcept
    : viewWidth(width), viewHeight(height), playheadPpq(playhead), lowPitch(pitchLow),
      highPitch(std::max(pitchHigh, pitchLow + kMinimumPitchSpan)),
      beatPixels(std::min(width * kPlayheadFraction / kBeatsBehind, width * kAheadFraction / kBeatsAhead))
{
}

float ViewTransform::playheadX() const noexcept
{
    return viewWidth * kPlayheadFraction;
}

float ViewTransform::x(double ppq) const noexcept
{
    return playheadX() + static_cast<float>(ppq - playheadPpq) * beatPixels;
}

float ViewTransform::y(float note) const noexcept
{
    return viewHeight * (highEdge() - note) / (highEdge() - lowEdge());
}

ViewPoint ViewTransform::point(double ppq, float note) const noexcept
{
    return {x(ppq), y(note)};
}

float ViewTransform::rowHeight() const noexcept
{
    return viewHeight / (highEdge() - lowEdge());
}

double ViewTransform::firstVisiblePpq() const noexcept
{
    return beatPixels > 0.0f ? playheadPpq - static_cast<double>(playheadX() / beatPixels) : playheadPpq;
}

double ViewTransform::lastVisiblePpq() const noexcept
{
    return beatPixels > 0.0f ? playheadPpq + static_cast<double>((viewWidth - playheadX()) / beatPixels)
                             : playheadPpq;
}

void PitchRangeSmoother::setTarget(float low, float high) noexcept
{
    if (!initialised)
    {
        initialised = true;
        startLow = targetLow = currentLow = low;
        startHigh = targetHigh = currentHigh = high;
        elapsed = kDurationSeconds;
        return;
    }

    if (low == targetLow && high == targetHigh)
        return;

    startLow = currentLow;
    startHigh = currentHigh;
    targetLow = low;
    targetHigh = high;
    elapsed = 0.0;
}

void PitchRangeSmoother::advance(double seconds) noexcept
{
    elapsed = std::min(kDurationSeconds, elapsed + std::max(0.0, seconds));
    const double amount = elapsed / kDurationSeconds;
    currentLow = elapsed >= kDurationSeconds ? targetLow : interpolate(startLow, targetLow, amount);
    currentHigh = elapsed >= kDurationSeconds ? targetHigh : interpolate(startHigh, targetHigh, amount);
}
}
