#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

namespace arpe
{
enum class InspireSection : std::uint8_t
{
    Harmony,
    Arp,
    Improv,
    Band,
    Sound
};

inline constexpr int kInspireSectionCount = 5;

using InspireLocks = std::array<bool, kInspireSectionCount>;

struct InspireRule
{
    juce::String parameterId;
    InspireSection section;
    float low;
    float high;
    std::vector<int> choices;
};

class Inspire
{
public:
    static juce::String nameOf(InspireSection section);
    static const std::vector<InspireRule>& rules();
    static void apply(juce::AudioProcessorValueTreeState& state, const InspireLocks& locks, std::uint32_t seed);
};
}
