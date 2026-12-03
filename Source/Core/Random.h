#pragma once

#include <cstdint>

namespace arpe
{
class Random
{
public:
    explicit constexpr Random(std::uint64_t seed) noexcept : state(seed) {}

    constexpr std::uint64_t nextUInt64() noexcept
    {
        state += kGoldenGamma;
        return finalize(state);
    }

    constexpr float nextFloat() noexcept
    {
        return static_cast<float>(nextUInt64() >> kFloatDiscardedBits) * kFloatUnit;
    }

    constexpr int nextInt(int bound) noexcept
    {
        if (bound <= 0)
            return 0;

        const std::uint64_t highBits = nextUInt64() >> kHalfWordBits;
        return static_cast<int>((highBits * static_cast<std::uint64_t>(bound)) >> kHalfWordBits);
    }

    static constexpr std::uint64_t mix(std::uint64_t seed, std::uint64_t a, std::uint64_t b) noexcept
    {
        const std::uint64_t seeded = finalize(seed + kGoldenGamma);
        const std::uint64_t withA = finalize(seeded ^ (a + kGoldenGamma));
        return finalize(withA ^ (b + kGoldenGamma));
    }

private:
    static constexpr std::uint64_t kGoldenGamma = 0x9e3779b97f4a7c15ULL;
    static constexpr std::uint64_t kFirstMultiplier = 0xbf58476d1ce4e5b9ULL;
    static constexpr std::uint64_t kSecondMultiplier = 0x94d049bb133111ebULL;
    static constexpr int kFirstShift = 30;
    static constexpr int kSecondShift = 27;
    static constexpr int kThirdShift = 31;
    static constexpr int kWordBits = 64;
    static constexpr int kHalfWordBits = 32;
    static constexpr int kFloatMantissaBits = 24;
    static constexpr int kFloatDiscardedBits = kWordBits - kFloatMantissaBits;
    static constexpr float kFloatUnit = 1.0f / static_cast<float>(std::uint64_t{1} << kFloatMantissaBits);

    static constexpr std::uint64_t finalize(std::uint64_t value) noexcept
    {
        value = (value ^ (value >> kFirstShift)) * kFirstMultiplier;
        value = (value ^ (value >> kSecondShift)) * kSecondMultiplier;
        return value ^ (value >> kThirdShift);
    }

    std::uint64_t state;
};
}
