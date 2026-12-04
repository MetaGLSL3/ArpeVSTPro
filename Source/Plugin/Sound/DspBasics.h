#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>

namespace arpe::dsp
{
inline constexpr double kTwoPi = 6.283185307179586476925286766559;
inline constexpr double kReferenceFrequency = 440.0;
inline constexpr int kReferenceNote = 69;
inline constexpr double kSemitonesPerOctave = 12.0;
inline constexpr float kSilence = 1.0e-4f;
inline constexpr double kHighestRatio = 0.45;

inline double frequencyOf(double note) noexcept
{
    return kReferenceFrequency * std::pow(2.0, (note - kReferenceNote) / kSemitonesPerOctave);
}

inline double ratioOfCents(double cents) noexcept
{
    constexpr double kCentsPerOctave = 1200.0;
    return std::pow(2.0, cents / kCentsPerOctave);
}

inline float decayCoefficient(double seconds, double sampleRate) noexcept
{
    if (seconds <= 0.0 || sampleRate <= 0.0)
        return 0.0f;
    return static_cast<float>(std::exp(-1.0 / (seconds * sampleRate)));
}

inline float onePoleCoefficient(double cutoff, double sampleRate) noexcept
{
    const double limited = std::clamp(cutoff, 1.0, kHighestRatio * sampleRate);
    return static_cast<float>(1.0 - std::exp(-kTwoPi * limited / sampleRate));
}

inline double wrap(double phase) noexcept
{
    return phase - std::floor(phase);
}

inline double advance(double phase, double increment) noexcept
{
    const double next = phase + increment;
    return next >= 1.0 ? next - 1.0 : next;
}

inline float ringCoefficient(double secondsToSilence, double sampleRate) noexcept
{
    constexpr double kTimeConstantsToSilence = 9.21;
    return decayCoefficient(secondsToSilence / kTimeConstantsToSilence, sampleRate);
}

inline double polyBlep(double phase, double increment) noexcept
{
    if (increment <= 0.0)
        return 0.0;
    if (phase < increment)
    {
        const double t = phase / increment;
        return t + t - t * t - 1.0;
    }
    if (phase > 1.0 - increment)
    {
        const double t = (phase - 1.0) / increment;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}

inline double saw(double phase, double increment) noexcept
{
    return 2.0 * phase - 1.0 - polyBlep(phase, increment);
}

inline double square(double phase, double increment) noexcept
{
    constexpr double kHalf = 0.5;
    const double value = phase < kHalf ? 1.0 : -1.0;
    return value + polyBlep(phase, increment) - polyBlep(wrap(phase + kHalf), increment);
}

inline double triangle(double phase) noexcept
{
    constexpr double kQuarter = 0.25;
    constexpr double kThreeQuarters = 0.75;
    constexpr double kSlope = 4.0;
    if (phase < kQuarter)
        return kSlope * phase;
    if (phase < kThreeQuarters)
        return 2.0 - kSlope * phase;
    return kSlope * phase - kSlope;
}

class SineTable
{
public:
    static constexpr int kSize = 4096;

    SineTable() noexcept
    {
        for (int index = 0; index <= kSize; ++index)
            values[static_cast<std::size_t>(index)] = static_cast<float>(std::sin(kTwoPi * index / kSize));
    }

    float at(double phase) const noexcept
    {
        double fraction = phase - static_cast<double>(static_cast<std::int64_t>(phase));
        if (fraction < 0.0)
            fraction += 1.0;
        const double position = fraction * kSize;
        const auto index = static_cast<std::size_t>(position);
        const auto weight = static_cast<float>(position - static_cast<double>(index));
        const float low = values[index];
        return low + weight * (values[index + 1] - low);
    }

private:
    std::array<float, kSize + 1> values{};
};

inline const SineTable kSineTable{};

inline double sine(double phase) noexcept
{
    return kSineTable.at(phase);
}

class Noise
{
public:
    void seed(std::uint32_t value) noexcept { state = value != 0 ? value : kDefaultSeed; }

    float next() noexcept
    {
        state ^= state << kFirstShift;
        state ^= state >> kSecondShift;
        state ^= state << kThirdShift;
        return static_cast<float>(state) * kScale - 1.0f;
    }

private:
    static constexpr std::uint32_t kDefaultSeed = 0x9e3779b9u;
    static constexpr int kFirstShift = 13;
    static constexpr int kSecondShift = 17;
    static constexpr int kThirdShift = 5;
    static constexpr float kScale = 2.0f / 4294967295.0f;

    std::uint32_t state = kDefaultSeed;
};

class OnePole
{
public:
    void setCoefficient(float value) noexcept { coefficient = value; }
    void reset() noexcept { state = 0.0f; }
    float lowPass(float input) noexcept
    {
        state += coefficient * (input - state);
        return state;
    }
    float highPass(float input) noexcept { return input - lowPass(input); }

private:
    float coefficient = 1.0f;
    float state = 0.0f;
};

class Envelope
{
public:
    void configure(double sampleRate, double attack, double decay, float sustainLevel, double release) noexcept
    {
        attackStep = attack > 0.0 ? static_cast<float>(1.0 / (attack * sampleRate)) : 1.0f;
        decayFactor = decayCoefficient(decay, sampleRate);
        sustain = sustainLevel;
        releaseFactor = ringCoefficient(release, sampleRate);
    }

    void start() noexcept
    {
        stage = Stage::Attack;
        level = 0.0f;
    }

    void release() noexcept
    {
        if (stage != Stage::Idle)
            stage = Stage::Release;
    }

    bool active() const noexcept { return stage != Stage::Idle; }
    bool releasing() const noexcept { return stage == Stage::Release; }
    float value() const noexcept { return level; }

    float next() noexcept
    {
        switch (stage)
        {
        case Stage::Attack:
            level += attackStep;
            if (level >= 1.0f)
            {
                level = 1.0f;
                stage = Stage::Decay;
            }
            break;
        case Stage::Decay:
            level = sustain + (level - sustain) * decayFactor;
            if (sustain <= 0.0f && level < kSilence)
                stage = Stage::Idle;
            break;
        case Stage::Release:
            level *= releaseFactor;
            if (level < kSilence)
                stage = Stage::Idle;
            break;
        case Stage::Idle:
            level = 0.0f;
            break;
        }
        return level;
    }

private:
    enum class Stage : std::uint8_t
    {
        Idle,
        Attack,
        Decay,
        Release
    };

    Stage stage = Stage::Idle;
    float level = 0.0f;
    float attackStep = 1.0f;
    float decayFactor = 0.0f;
    float sustain = 0.0f;
    float releaseFactor = 0.0f;
};
}
