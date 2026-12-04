#include "Plugin/TransportClock.h"

#include <algorithm>
#include <cmath>

namespace arpe
{
namespace
{
constexpr double kSecondsPerMinute = 60.0;
constexpr double kMinimumBpm = 1.0;
constexpr double kInternalStartPpq = 0.0;
}

void TransportClock::prepare(double newSampleRate) noexcept
{
    if (newSampleRate <= 0.0 || newSampleRate == sampleRate)
        return;

    anchorInternal(internalPosition(), 0.0);
    sampleRate = newSampleRate;
}

double TransportClock::internalPosition() const noexcept
{
    if (anchorSamplesPerQuarter <= 0.0)
        return anchorPpq;
    return anchorPpq + static_cast<double>(samplesSinceAnchor) / anchorSamplesPerQuarter;
}

void TransportClock::anchorInternal(double ppq, double samplesPerQuarter) noexcept
{
    anchorPpq = ppq;
    anchorSamplesPerQuarter = samplesPerQuarter;
    samplesSinceAnchor = 0;
}

ClockBlock TransportClock::advance(const HostTransport& host, bool hostSync, double internalBpm, bool internalPlay,
                                   int numSamples, const Meter& parameterMeter) noexcept
{
    const bool useHost = hostSync && host.hasPosition;
    const double bpm = std::max(kMinimumBpm, useHost && host.bpm > 0.0 ? host.bpm : internalBpm);
    const double samplesPerQuarter = sampleRate * kSecondsPerMinute / bpm;
    const int samples = std::max(0, numSamples);

    ClockBlock block{};
    block.samplesPerQuarter = samplesPerQuarter;
    block.meter = parameterMeter;

    if (useHost)
    {
        block.isPlaying = host.playing;
        block.ppqStart = host.ppq;
        if (const auto hostMeter = Meter::fromTimeSignature(host.timeSignatureNumerator, host.timeSignatureDenominator))
            block.meter = *hostMeter;
        internalWasPlaying = false;
    }
    else
    {
        if (internalPlay && !internalWasPlaying)
            anchorInternal(kInternalStartPpq, samplesPerQuarter);
        else if (samplesPerQuarter != anchorSamplesPerQuarter)
            anchorInternal(internalPosition(), samplesPerQuarter);

        internalWasPlaying = internalPlay;
        block.isPlaying = internalPlay;
        block.ppqStart = internalPosition();
    }

    block.didJump = hasPreviousBlock && std::abs(block.ppqStart - previousPpqEnd) > kJumpTolerance;
    if (hasPreviousBlock && !block.didJump)
        block.ppqStart = previousPpqEnd;

    if (!useHost && block.isPlaying)
    {
        samplesSinceAnchor += samples;
        block.ppqEnd = internalPosition();
    }
    else
    {
        const double blockBeats = block.isPlaying ? static_cast<double>(samples) / samplesPerQuarter : 0.0;
        block.ppqEnd = block.ppqStart + blockBeats;
    }

    block.segmentCount = 0;

    if (samples > 0)
    {
        block.segments[0] = ClockSegment{block.ppqStart, block.ppqEnd, 0, samples};
        block.segmentCount = 1;
        if (useHost && block.isPlaying)
            splitAtLoop(host, block, samples);
    }

    hasPreviousBlock = true;
    previousPpqEnd = block.ppqEnd;
    return block;
}

void TransportClock::splitAtLoop(const HostTransport& host, ClockBlock& block, int numSamples) const noexcept
{
    const bool validLoop = host.looping && host.loopEnd > host.loopStart;
    if (!validLoop || block.ppqStart >= host.loopEnd || block.ppqEnd <= host.loopEnd)
        return;

    const auto beforeLoopEnd = std::llround((host.loopEnd - block.ppqStart) * block.samplesPerQuarter);
    const int firstSamples = static_cast<int>(std::clamp<long long>(beforeLoopEnd, 0, numSamples));
    const int secondSamples = numSamples - firstSamples;
    const double secondEnd = host.loopStart + static_cast<double>(secondSamples) / block.samplesPerQuarter;

    if (firstSamples == 0)
    {
        block.segments[0] = ClockSegment{host.loopStart, secondEnd, 0, numSamples};
    }
    else if (secondSamples == 0)
    {
        block.segments[0] = ClockSegment{block.ppqStart, host.loopEnd, 0, numSamples};
        block.ppqEnd = host.loopEnd;
        return;
    }
    else
    {
        block.segments[0] = ClockSegment{block.ppqStart, host.loopEnd, 0, firstSamples};
        block.segments[1] = ClockSegment{host.loopStart, secondEnd, firstSamples, secondSamples};
        block.segmentCount = 2;
    }

    block.ppqEnd = secondEnd;
}

HostTransport TransportClock::readHost(juce::AudioPlayHead* playHead)
{
    HostTransport transport;
    if (playHead == nullptr)
        return transport;

    const auto position = playHead->getPosition();
    if (!position)
        return transport;

    const auto ppq = position->getPpqPosition();
    if (!ppq)
        return transport;

    transport.hasPosition = true;
    transport.ppq = *ppq;
    transport.playing = position->getIsPlaying();
    transport.bpm = position->getBpm().orFallback(0.0);
    transport.looping = position->getIsLooping();

    if (const auto signature = position->getTimeSignature())
    {
        transport.timeSignatureNumerator = signature->numerator;
        transport.timeSignatureDenominator = signature->denominator;
    }

    if (const auto loop = position->getLoopPoints())
    {
        transport.loopStart = loop->ppqStart;
        transport.loopEnd = loop->ppqEnd;
    }

    return transport;
}
}
