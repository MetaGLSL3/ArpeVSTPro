#include "Plugin/SnapshotPublisher.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr double kSecondsPerMinute = 60.0;
}

void SnapshotPublisher::publish(const ChordVoiceSnapshot& snapshot) noexcept
{
    canvasBuffer.writeSlot() = snapshot;
    canvasBuffer.publish();
    interfaceBuffer.writeSlot() = snapshot;
    interfaceBuffer.publish();
}

double SnapshotPublisher::extrapolatedPpq(const ChordVoiceSnapshot& snapshot, double elapsedSeconds) noexcept
{
    if (!snapshot.playing)
        return snapshot.ppq;

    const double elapsed = std::clamp(elapsedSeconds, 0.0, kMaximumExtrapolationSeconds);
    return snapshot.ppq + elapsed * static_cast<double>(snapshot.beatsPerMinute) / kSecondsPerMinute;
}
}
