#pragma once

#include <array>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Core/Theory/Meter.h"

namespace arpe
{
struct HostTransport
{
    bool hasPosition = false;
    bool playing = false;
    double ppq = 0.0;
    double bpm = 0.0;
    bool looping = false;
    double loopStart = 0.0;
    double loopEnd = 0.0;
    int timeSignatureNumerator = 0;
    int timeSignatureDenominator = 0;
};

struct ClockSegment
{
    double ppqStart;
    double ppqEnd;
    int sampleStart;
    int numSamples;
};

struct ClockBlock
{
    double ppqStart;
    double ppqEnd;
    double samplesPerQuarter;
    bool isPlaying;
    bool didJump;
    Meter meter;
    std::array<ClockSegment, 2> segments;
    int segmentCount;
};

class TransportClock
{
public:
    static constexpr double kJumpTolerance = 0.001;

    void prepare(double newSampleRate) noexcept;
    ClockBlock advance(const HostTransport& host, bool hostSync, double internalBpm, bool internalPlay,
                       int numSamples, const Meter& parameterMeter = Meter{}) noexcept;

    static HostTransport readHost(juce::AudioPlayHead* playHead);

private:
    double internalPosition() const noexcept;
    void anchorInternal(double ppq, double samplesPerQuarter) noexcept;
    void splitAtLoop(const HostTransport& host, ClockBlock& block, int numSamples) const noexcept;

    double sampleRate = 44100.0;
    double anchorPpq = 0.0;
    double anchorSamplesPerQuarter = 0.0;
    std::int64_t samplesSinceAnchor = 0;
    bool internalWasPlaying = false;
    bool hasPreviousBlock = false;
    double previousPpqEnd = 0.0;
};
}
