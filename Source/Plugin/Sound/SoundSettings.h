#pragma once

#include <cstdint>

namespace arpe
{
enum class DelayTime : std::uint8_t
{
    Eighth,
    DottedEighth,
    Quarter
};

inline constexpr int kDelayTimeCount = 3;

struct SoundSettings
{
    bool enabled = true;
    float brightness = 0.6f;
    float masterGain = 1.0f;
    float reverbSize = 0.5f;
    float reverbLevel = 0.3f;
    DelayTime delayTime = DelayTime::DottedEighth;
    float delayFeedback = 0.35f;
};
}
