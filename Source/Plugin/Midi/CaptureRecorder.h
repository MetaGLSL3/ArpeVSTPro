#pragma once

#include <deque>
#include <vector>
#include <juce_core/juce_core.h>

#include "Core/Performance/CaptureFifo.h"

namespace arpe
{
class CaptureRecorder
{
public:
    static constexpr int kBars = 64;

    void drain(CaptureFifo& fifo, double beatsPerBar);
    std::vector<PlayedNote> notes() const { return {captured.begin(), captured.end()}; }
    double windowStart(double beatsPerBar) const noexcept;
    double latest() const noexcept { return latestPpq; }
    void addMarker(double ppq, const juce::String& name);
    const std::vector<std::pair<double, juce::String>>& markers() const noexcept { return capturedMarkers; }
    void clear() noexcept;

private:
    void add(PlayedNote note);
    void trim(double beatsPerBar);

    std::deque<PlayedNote> captured;
    double latestPpq = 0.0;
    double timelineOffset = 0.0;
    bool started = false;
    std::vector<std::pair<double, juce::String>> capturedMarkers;
};
}
