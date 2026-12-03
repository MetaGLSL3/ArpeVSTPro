#pragma once

namespace arpe
{
struct ViewPoint
{
    float x;
    float y;

    friend bool operator==(const ViewPoint&, const ViewPoint&) = default;
};

class ViewTransform
{
public:
    static constexpr float kPlayheadFraction = 0.35f;
    static constexpr float kBeatsBehind = 4.0f;
    static constexpr float kBeatsAhead = 8.0f;
    static constexpr float kRowHalfHeight = 0.5f;

    ViewTransform(float width, float height, double playheadPpq, float pitchLow, float pitchHigh) noexcept;

    float x(double ppq) const noexcept;
    float y(float note) const noexcept;
    ViewPoint point(double ppq, float note) const noexcept;

    float width() const noexcept { return viewWidth; }
    float height() const noexcept { return viewHeight; }
    double playhead() const noexcept { return playheadPpq; }
    float playheadX() const noexcept;
    float pixelsPerBeat() const noexcept { return beatPixels; }
    float rowHeight() const noexcept;
    float lowestPitch() const noexcept { return lowPitch; }
    float highestPitch() const noexcept { return highPitch; }
    double firstVisiblePpq() const noexcept;
    double lastVisiblePpq() const noexcept;

private:
    float lowEdge() const noexcept { return lowPitch - kRowHalfHeight; }
    float highEdge() const noexcept { return highPitch + kRowHalfHeight; }

    float viewWidth;
    float viewHeight;
    double playheadPpq;
    float lowPitch;
    float highPitch;
    float beatPixels;
};

class PitchRangeSmoother
{
public:
    static constexpr double kDurationSeconds = 0.15;

    void setTarget(float low, float high) noexcept;
    void advance(double seconds) noexcept;

    float low() const noexcept { return currentLow; }
    float high() const noexcept { return currentHigh; }

private:
    bool initialised = false;
    float startLow = 0.0f;
    float startHigh = 0.0f;
    float targetLow = 0.0f;
    float targetHigh = 0.0f;
    float currentLow = 0.0f;
    float currentHigh = 0.0f;
    double elapsed = 0.0;
};
}
