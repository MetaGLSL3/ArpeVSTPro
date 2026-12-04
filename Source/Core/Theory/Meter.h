#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace arpe
{
enum class MeterKind : std::uint8_t
{
    TwoFour,
    ThreeFour,
    FourFour,
    FiveFour,
    SixEight,
    SevenEight,
    NineEight,
    TwelveEight
};

inline constexpr int kMeterCount = 8;

class Meter
{
public:
    static constexpr int kMaxGroups = 4;
    static constexpr double kDownbeatWeight = 1.0;
    static constexpr double kGroupWeight = 0.9;
    static constexpr double kBeatWeight = 0.8;
    static constexpr double kEighthWeight = 0.6;
    static constexpr double kOtherWeight = 0.45;

    Meter() noexcept;
    explicit Meter(MeterKind kind) noexcept;

    static std::optional<Meter> fromTimeSignature(int numerator, int denominator) noexcept;

    MeterKind kind() const noexcept { return meterKind; }
    int numerator() const noexcept;
    int denominator() const noexcept;
    double beatsPerBar() const noexcept;
    int groupCount() const noexcept;
    int groupEighths(int group) const noexcept;

    std::int64_t barIndex(double ppq) const noexcept;
    double barStart(std::int64_t bar) const noexcept;
    double positionInBar(double ppq) const noexcept;
    double metricWeight(double ppq) const noexcept;

    friend bool operator==(const Meter& a, const Meter& b) noexcept { return a.meterKind == b.meterKind; }

private:
    MeterKind meterKind;
};
}
