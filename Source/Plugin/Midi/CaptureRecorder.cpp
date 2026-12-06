#include "Plugin/Midi/CaptureRecorder.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr double kBackwardTolerance = 1.0e-6;
}

void CaptureRecorder::add(PlayedNote note)
{
    double position = note.ppq + timelineOffset;
    if (started && position < latestPpq - kBackwardTolerance)
    {
        timelineOffset += latestPpq - position;
        position = latestPpq;
    }
    note.ppq = position;
    latestPpq = std::max(latestPpq, position);
    started = true;
    captured.push_back(note);
}

void CaptureRecorder::trim(double beatsPerBar)
{
    const double start = windowStart(beatsPerBar);
    while (!captured.empty() && captured.front().ppq < start)
        captured.pop_front();
}

double CaptureRecorder::windowStart(double beatsPerBar) const noexcept
{
    return latestPpq - kBars * beatsPerBar;
}

void CaptureRecorder::drain(CaptureFifo& fifo, double beatsPerBar)
{
    fifo.drain([this](const PlayedNote& note) { add(note); });
    trim(beatsPerBar);
}

void CaptureRecorder::clear() noexcept
{
    captured.clear();
    latestPpq = 0.0;
    timelineOffset = 0.0;
    started = false;
    capturedMarkers.clear();
}

void CaptureRecorder::addMarker(double ppq, const juce::String& name)
{
    capturedMarkers.push_back({ppq + timelineOffset, name});
}
}
