#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Core/Theory/Meter.h"
#include "Plugin/TransportClock.h"

namespace
{
struct MeterCase
{
    arpe::MeterKind kind;
    int numerator;
    int denominator;
    double beatsPerBar;
    std::vector<double> eighthWeights;
};

constexpr double kDown = 1.0;
constexpr double kGroup = 0.9;
constexpr double kBeat = 0.8;
constexpr double kEighth = 0.6;
constexpr double kOther = 0.45;
constexpr double kEighthLength = 0.5;
constexpr double kSixteenthLength = 0.25;
constexpr int kEighthsPerQuarter = 2;
constexpr double kLastPpq = 64.0;

const std::vector<MeterCase>& meterCases()
{
    static const std::vector<MeterCase> cases{
        {arpe::MeterKind::TwoFour, 2, 4, 2.0, {kDown, kEighth, kGroup, kEighth}},
        {arpe::MeterKind::ThreeFour, 3, 4, 3.0, {kDown, kEighth, kGroup, kEighth, kGroup, kEighth}},
        {arpe::MeterKind::FourFour, 4, 4, 4.0,
         {kDown, kEighth, kGroup, kEighth, kGroup, kEighth, kGroup, kEighth}},
        {arpe::MeterKind::FiveFour, 5, 4, 5.0,
         {kDown, kEighth, kBeat, kEighth, kBeat, kEighth, kGroup, kEighth, kBeat, kEighth}},
        {arpe::MeterKind::SixEight, 6, 8, 3.0, {kDown, kEighth, kBeat, kGroup, kBeat, kEighth}},
        {arpe::MeterKind::SevenEight, 7, 8, 3.5, {kDown, kEighth, kGroup, kEighth, kGroup, kEighth, kBeat}},
        {arpe::MeterKind::NineEight, 9, 8, 4.5,
         {kDown, kEighth, kBeat, kGroup, kBeat, kEighth, kGroup, kEighth, kBeat}},
        {arpe::MeterKind::TwelveEight, 12, 8, 6.0,
         {kDown, kEighth, kBeat, kGroup, kBeat, kEighth, kGroup, kEighth, kBeat, kGroup, kBeat, kEighth}},
    };
    return cases;
}

std::int64_t barOfEighth(const MeterCase& meter, std::int64_t eighth)
{
    return eighth / static_cast<std::int64_t>(meter.eighthWeights.size());
}
}

TEST_CASE("meter reports its signature and bar length", "[meter]")
{
    REQUIRE(meterCases().size() == static_cast<std::size_t>(arpe::kMeterCount));
    for (const auto& expected : meterCases())
    {
        const arpe::Meter meter{expected.kind};
        CHECK(meter.numerator() == expected.numerator);
        CHECK(meter.denominator() == expected.denominator);
        CHECK(meter.beatsPerBar() == expected.beatsPerBar);
    }
    CHECK(arpe::Meter{}.kind() == arpe::MeterKind::FourFour);
}

TEST_CASE("meter beat groups follow the signature", "[meter]")
{
    const arpe::Meter sevenEight{arpe::MeterKind::SevenEight};
    REQUIRE(sevenEight.groupCount() == 3);
    CHECK(sevenEight.groupEighths(0) == 2);
    CHECK(sevenEight.groupEighths(1) == 2);
    CHECK(sevenEight.groupEighths(2) == 3);

    const arpe::Meter fiveFour{arpe::MeterKind::FiveFour};
    REQUIRE(fiveFour.groupCount() == 2);
    CHECK(fiveFour.groupEighths(0) == 3 * kEighthsPerQuarter);
    CHECK(fiveFour.groupEighths(1) == 2 * kEighthsPerQuarter);

    const arpe::Meter sixEight{arpe::MeterKind::SixEight};
    CHECK(sixEight.groupCount() == 2);
    CHECK(sixEight.groupEighths(0) == 3);
    CHECK(sixEight.groupEighths(1) == 3);

    CHECK(arpe::Meter{arpe::MeterKind::NineEight}.groupCount() == 3);
    CHECK(arpe::Meter{arpe::MeterKind::TwelveEight}.groupCount() == 4);
}

TEST_CASE("metric weight at every eighth of every meter", "[meter]")
{
    for (const auto& expected : meterCases())
    {
        const arpe::Meter meter{expected.kind};
        INFO("meter " << expected.numerator << "/" << expected.denominator);
        for (std::size_t bar = 0; bar < 3; ++bar)
        {
            for (std::size_t eighth = 0; eighth < expected.eighthWeights.size(); ++eighth)
            {
                const double ppq = static_cast<double>(bar) * expected.beatsPerBar +
                                   static_cast<double>(eighth) * kEighthLength;
                INFO("bar " << bar << " eighth " << eighth);
                CHECK(meter.metricWeight(ppq) == expected.eighthWeights[eighth]);
            }
        }
    }
}

TEST_CASE("metric weight of off-grid positions and negative time", "[meter]")
{
    for (const auto& expected : meterCases())
    {
        const arpe::Meter meter{expected.kind};
        CHECK(meter.metricWeight(kSixteenthLength) == kOther);
        CHECK(meter.metricWeight(kEighthLength + kSixteenthLength) == kOther);
        CHECK(meter.metricWeight(-expected.beatsPerBar) == kDown);
        CHECK(meter.metricWeight(expected.beatsPerBar * 5.0 - 1.0e-9) == kDown);
    }
}

TEST_CASE("bar index from ppq 0 to 64 for every meter", "[meter]")
{
    for (const auto& expected : meterCases())
    {
        const arpe::Meter meter{expected.kind};
        INFO("meter " << expected.numerator << "/" << expected.denominator);
        const auto lastEighth = static_cast<std::int64_t>(kLastPpq * kEighthsPerQuarter);
        for (std::int64_t eighth = 0; eighth <= lastEighth; ++eighth)
        {
            const double ppq = static_cast<double>(eighth) * kEighthLength;
            const std::int64_t bar = barOfEighth(expected, eighth);
            CHECK(meter.barIndex(ppq) == bar);
            CHECK(meter.barStart(bar) <= ppq + 1.0e-9);
            CHECK(meter.positionInBar(ppq) < expected.beatsPerBar);
        }
    }
}

TEST_CASE("time signatures map to supported meters", "[meter]")
{
    for (const auto& expected : meterCases())
    {
        const auto meter = arpe::Meter::fromTimeSignature(expected.numerator, expected.denominator);
        REQUIRE(meter.has_value());
        CHECK(meter->kind() == expected.kind);
    }
    CHECK_FALSE(arpe::Meter::fromTimeSignature(11, 8).has_value());
    CHECK_FALSE(arpe::Meter::fromTimeSignature(0, 0).has_value());
    CHECK_FALSE(arpe::Meter::fromTimeSignature(4, 2).has_value());
}

TEST_CASE("host time signature overrides the meter parameter with host sync", "[meter][clock]")
{
    constexpr double kBpm = 120.0;
    constexpr double kSampleRate = 48000.0;
    constexpr int kBlock = 512;
    const arpe::Meter parameter{arpe::MeterKind::FourFour};

    arpe::HostTransport host;
    host.hasPosition = true;
    host.playing = true;
    host.bpm = kBpm;
    host.timeSignatureNumerator = 3;
    host.timeSignatureDenominator = 4;

    arpe::TransportClock clock;
    clock.prepare(kSampleRate);

    CHECK(clock.advance(host, true, kBpm, true, kBlock, parameter).meter.kind() == arpe::MeterKind::ThreeFour);
    CHECK(clock.advance(host, false, kBpm, true, kBlock, parameter).meter.kind() == arpe::MeterKind::FourFour);

    host.timeSignatureNumerator = 11;
    host.timeSignatureDenominator = 8;
    CHECK(clock.advance(host, true, kBpm, true, kBlock, parameter).meter.kind() == arpe::MeterKind::FourFour);

    host.timeSignatureNumerator = 0;
    host.timeSignatureDenominator = 0;
    CHECK(clock.advance(host, true, kBpm, true, kBlock, parameter).meter.kind() == arpe::MeterKind::FourFour);

    host.hasPosition = false;
    host.timeSignatureNumerator = 3;
    host.timeSignatureDenominator = 4;
    CHECK(clock.advance(host, true, kBpm, true, kBlock, parameter).meter.kind() == arpe::MeterKind::FourFour);

    const arpe::Meter sixEight{arpe::MeterKind::SixEight};
    CHECK(clock.advance({}, false, kBpm, true, kBlock, sixEight).meter.kind() == arpe::MeterKind::SixEight);
}
