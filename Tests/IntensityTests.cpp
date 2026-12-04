#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include "Core/Improv/IntensityArc.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::IntensityArc;

constexpr double kTolerance = 1.0e-9;
constexpr int kBars = 128;

struct Activity
{
    double onsetsPerBar = 0.0;
    double meanPitch = 0.0;
};

Activity activityAt(float intensity)
{
    int notes = 0;
    double pitchSum = 0.0;
    int bars = 0;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request();
        request.settings.intensity = intensity;
        for (std::uint64_t seed = 1; seed <= 3; ++seed)
        {
            request.settings.seed = seed;
            for (const auto& plan : arpetest::planBars(request, kBars))
                for (const auto& note : plan.notes)
                {
                    ++notes;
                    pitchSum += note.note;
                }
            bars += kBars;
        }
    }
    return {static_cast<double>(notes) / bars, notes == 0 ? 0.0 : pitchSum / notes};
}
}

TEST_CASE("the solo build curve rises to its peak at three quarters and settles", "[improv][intensity]")
{
    CHECK(std::abs(IntensityArc::buildCurve(0.0) - 0.3) < kTolerance);
    CHECK(std::abs(IntensityArc::buildCurve(0.375) - 0.6) < kTolerance);
    CHECK(std::abs(IntensityArc::buildCurve(0.75) - 0.9) < kTolerance);
    CHECK(std::abs(IntensityArc::buildCurve(1.0) - 0.55) < kTolerance);

    arpe::ImprovSettings settings;
    settings.intensity = 0.8f;
    CHECK(std::abs(IntensityArc::at(settings, 17) - 0.8) < 1.0e-6);

    settings.build = true;
    settings.buildBars = 32;
    CHECK(std::abs(IntensityArc::at(settings, 0) - 0.3) < kTolerance);
    CHECK(std::abs(IntensityArc::at(settings, 24) - 0.9) < kTolerance);
    CHECK(std::abs(IntensityArc::at(settings, 32) - 0.3) < kTolerance);
    CHECK(std::abs(IntensityArc::at(settings, 56) - 0.9) < kTolerance);
    CHECK(std::abs(IntensityArc::at(settings, -8) - 0.9) < kTolerance);
    CHECK(IntensityArc::at(settings, 31) > 0.55);
    CHECK(IntensityArc::at(settings, 31) < 0.9);
}

TEST_CASE("intensity scales density, register, costs, phrase length and subdivision", "[improv][intensity]")
{
    CHECK(std::abs(IntensityArc::densityFactor(0.0) - 0.5) < kTolerance);
    CHECK(std::abs(IntensityArc::densityFactor(1.0) - 1.6) < kTolerance);
    CHECK(std::abs(IntensityArc::registerLift(0.0)) < kTolerance);
    CHECK(std::abs(IntensityArc::registerLift(1.0) - 7.0) < kTolerance);
    CHECK(std::abs(IntensityArc::costScale(0.0) - 1.3) < kTolerance);
    CHECK(std::abs(IntensityArc::costScale(1.0) - 0.7) < kTolerance);
    CHECK(std::abs(IntensityArc::lengthFactor(0.0) - 1.2) < kTolerance);
    CHECK(std::abs(IntensityArc::lengthFactor(1.0) - 0.7) < kTolerance);

    CHECK(IntensityArc::finestRate(arpe::GridRate::Sixteenth, 0.1) == arpe::GridRate::Eighth);
    CHECK(IntensityArc::finestRate(arpe::GridRate::Sixteenth, 0.4) == arpe::GridRate::EighthTriplet);
    CHECK(IntensityArc::finestRate(arpe::GridRate::Sixteenth, 0.9) == arpe::GridRate::Sixteenth);
    CHECK(IntensityArc::finestRate(arpe::GridRate::Quarter, 0.1) == arpe::GridRate::Quarter);

    for (double value = 0.0; value < 1.0; value += 0.125)
    {
        CHECK(IntensityArc::densityFactor(value + 0.125) > IntensityArc::densityFactor(value));
        CHECK(IntensityArc::costScale(value + 0.125) < IntensityArc::costScale(value));
        CHECK(IntensityArc::lengthFactor(value + 0.125) < IntensityArc::lengthFactor(value));
    }
}

TEST_CASE("onsets per bar and mean pitch rise with intensity", "[improv][intensity]")
{
    std::vector<Activity> levels;
    for (const float intensity : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
        levels.push_back(activityAt(intensity));
    for (std::size_t index = 1; index < levels.size(); ++index)
    {
        INFO("level " << index << " onsets " << levels[index].onsetsPerBar << " pitch " << levels[index].meanPitch);
        CHECK(levels[index].onsetsPerBar > levels[index - 1].onsetsPerBar);
        CHECK(levels[index].meanPitch > levels[index - 1].meanPitch);
    }
}

TEST_CASE("a solo build is denser at three quarters than at its start", "[improv][intensity]")
{
    constexpr int kBuildBars = 32;
    constexpr int kWindowBars = 4;
    constexpr int kPeakBar = 22;
    constexpr int kCycles = 8;
    double openingNotes = 0.0;
    double openingBars = 0.0;
    double peakNotes = 0.0;
    double peakBars = 0.0;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request();
        request.settings.build = true;
        request.settings.buildBars = kBuildBars;
        request.settings.density = 0.25f;
        request.settings.phraseBars = 4;
        for (std::uint64_t seed = 1; seed <= 6; ++seed)
        {
            request.settings.seed = seed;
            const double barBeats = request.settings.meter.beatsPerBar();
            for (const auto& plan : arpetest::planBars(request, kBuildBars * kCycles))
            {
                for (std::int64_t bar = plan.slot.startBar; bar < plan.slot.startBar + plan.slot.lengthBars; ++bar)
                {
                    const auto within = static_cast<int>(bar % kBuildBars);
                    double notes = 0.0;
                    for (const auto& note : plan.notes)
                        notes += static_cast<std::int64_t>(std::floor(note.ppq / barBeats)) == bar ? 1.0 : 0.0;
                    if (within < kWindowBars)
                    {
                        openingNotes += notes;
                        openingBars += 1.0;
                    }
                    else if (within >= kPeakBar && within < kPeakBar + kWindowBars)
                    {
                        peakNotes += notes;
                        peakBars += 1.0;
                    }
                }
            }
        }
    }
    REQUIRE(openingBars > 100.0);
    REQUIRE(peakBars > 100.0);
    const double opening = openingNotes / openingBars;
    const double peak = peakNotes / peakBars;
    INFO("opening " << opening << " peak " << peak);
    CHECK(peak >= 1.5 * opening);
}

TEST_CASE("phrase boundaries under a solo build follow the absolute bar", "[improv][intensity]")
{
    arpe::ImprovSettings settings;
    settings.build = true;
    settings.buildBars = 16;
    settings.phraseBars = 4;
    settings.seed = 99;
    std::vector<arpe::PhraseSlot> straight;
    std::int64_t bar = 0;
    while (bar < 256)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(settings, bar);
        straight.push_back(slot);
        bar = slot.nextStartBar;
    }
    for (const auto& slot : straight)
        for (std::int64_t inside = slot.startBar; inside < slot.nextStartBar; ++inside)
        {
            const auto located = arpe::PhrasePlanner::slotAt(settings, inside);
            REQUIRE(located.index == slot.index);
            REQUIRE(located.startBar == slot.startBar);
        }

    std::vector<int> lengthsEarly;
    std::vector<int> lengthsPeak;
    for (const auto& slot : straight)
    {
        const auto within = slot.startBar % settings.buildBars;
        if (within < 4)
            lengthsEarly.push_back(slot.lengthBars);
        else if (within >= 10 && within < 14)
            lengthsPeak.push_back(slot.lengthBars);
    }
    REQUIRE_FALSE(lengthsEarly.empty());
    REQUIRE_FALSE(lengthsPeak.empty());
    double early = 0.0;
    double high = 0.0;
    for (const int length : lengthsEarly)
        early += length;
    for (const int length : lengthsPeak)
        high += length;
    CHECK(early / static_cast<double>(lengthsEarly.size()) > high / static_cast<double>(lengthsPeak.size()));
}
