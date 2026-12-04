#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Core/Improv/RhythmVocabulary.h"
#include "Core/Theory/Meter.h"

namespace
{
constexpr int kBeats = 4000;
constexpr double kTolerance = 0.10;
constexpr std::uint64_t kSeed = 77;

struct Walk
{
    double onsetsPerBeat = 0.0;
    double syncopationPerBeat = 0.0;
    int offGridOnsets = 0;
    int cells = 0;
};

Walk walk(double density, double syncopationFraction, arpe::GridRate rate, int beats = kBeats)
{
    arpe::RhythmRequest request;
    request.density = density;
    request.syncopation = arpe::RhythmVocabulary::syncopationTarget(syncopationFraction, density);
    request.rate = rate;
    request.seed = kSeed;

    Walk result;
    double onsets = 0.0;
    double syncopation = 0.0;
    arpe::RhythmSequencer sequencer;
    sequencer.begin();
    for (int beat = 0; beat < beats;)
    {
        request.beatIndex = beat;
        const int index = sequencer.next(request);
        const auto& cell = arpe::RhythmVocabulary::cell(index);
        onsets += cell.onsetCount;
        syncopation += cell.syncopation;
        result.cells += 1;
        for (int onset = 0; onset < cell.onsetCount; ++onset)
        {
            const int halfTicks = cell.onsets[static_cast<std::size_t>(onset)].tick * 2;
            const int grid = static_cast<int>(std::lround(arpe::beatsPerStep(rate) * 2.0 * arpe::kTicksPerBeat));
            result.offGridOnsets += halfTicks % grid == 0 ? 0 : 1;
        }
        beat += cell.span;
    }
    result.onsetsPerBeat = onsets / beats;
    result.syncopationPerBeat = syncopation / beats;
    return result;
}
}

TEST_CASE("the rhythm library has at least forty cells that stay inside their span", "[improv][rhythm]")
{
    REQUIRE(arpe::RhythmVocabulary::cellCount() >= 40);
    for (int index = 0; index < arpe::RhythmVocabulary::cellCount(); ++index)
    {
        const auto& cell = arpe::RhythmVocabulary::cell(index);
        INFO("cell " << index);
        REQUIRE((cell.span == 1 || cell.span == 2));
        REQUIRE(cell.onsetCount <= arpe::kMaxCellOnsets);
        CHECK(cell.density == static_cast<float>(cell.onsetCount) / static_cast<float>(cell.span));
        CHECK(cell.styleMask != 0);

        const int length = cell.span * arpe::kTicksPerBeat;
        for (int onset = 0; onset < cell.onsetCount; ++onset)
        {
            const auto& current = cell.onsets[static_cast<std::size_t>(onset)];
            CHECK(current.duration > 0);
            CHECK(current.tick + current.duration <= length);
            if (onset + 1 < cell.onsetCount)
                CHECK(current.tick + current.duration <= cell.onsets[static_cast<std::size_t>(onset) + 1].tick);
            CHECK(cell.subdivision <= arpe::kTicksPerBeat);
            CHECK(current.tick % cell.subdivision == 0);
            CHECK(current.duration % cell.subdivision == 0);
        }
    }
}

TEST_CASE("cell metrics follow the definitions", "[improv][rhythm]")
{
    const auto& quarter = arpe::RhythmVocabulary::cell(0);
    CHECK(quarter.density == 1.0f);
    CHECK(quarter.syncopation == static_cast<float>(1.0 - arpe::Meter::kBeatWeight));
    CHECK(quarter.subdivision == arpe::kTicksPerBeat);

    const auto& rest = arpe::RhythmVocabulary::cell(arpe::RhythmVocabulary::kRestCell);
    CHECK(rest.onsetCount == 0);
    CHECK(rest.density == 0.0f);

    const auto& triplet = arpe::RhythmVocabulary::cell(9);
    CHECK(triplet.onsetCount == 3);
    CHECK(triplet.subdivision == 4);

    const auto& sixteenths = arpe::RhythmVocabulary::cell(4);
    CHECK(sixteenths.onsetCount == 4);
    CHECK(sixteenths.subdivision == 3);
}

TEST_CASE("the mean onsets per beat follows the target density", "[improv][rhythm]")
{
    for (const double target : {0.5, 1.0, 2.0, 3.0})
    {
        const auto result = walk(target, 0.35, arpe::GridRate::Sixteenth);
        INFO("target " << target << " mean " << result.onsetsPerBeat);
        CHECK(std::abs(result.onsetsPerBeat - target) <= target * kTolerance);
    }
}

TEST_CASE("the mean syncopation rises with the syncopation parameter", "[improv][rhythm]")
{
    double previous = -1.0;
    for (const double fraction : {0.0, 0.25, 0.5, 0.75, 1.0})
    {
        const auto result = walk(2.0, fraction, arpe::GridRate::Sixteenth);
        INFO("fraction " << fraction << " syncopation " << result.syncopationPerBeat);
        CHECK(result.syncopationPerBeat > previous);
        previous = result.syncopationPerBeat;
    }
}

TEST_CASE("an eighth note grid never produces sixteenths or triplets", "[improv][rhythm]")
{
    for (const double density : {0.5, 1.0, 2.0, 4.0})
        for (const double syncopation : {0.0, 0.5, 1.0})
        {
            const auto result = walk(density, syncopation, arpe::GridRate::Eighth);
            CHECK(result.offGridOnsets == 0);
        }

    for (const auto rate : {arpe::GridRate::Quarter, arpe::GridRate::EighthTriplet, arpe::GridRate::Sixteenth})
        CHECK(walk(3.0, 0.5, rate).offGridOnsets == 0);
}

TEST_CASE("the style mask restricts the candidate cells", "[improv][rhythm]")
{
    arpe::RhythmRequest request;
    request.density = 3.0;
    request.rate = arpe::GridRate::ThirtySecond;
    request.style.allowedMask = arpe::RhythmStyleBit::ballad;
    for (int beat = 0; beat < 500; ++beat)
    {
        request.beatIndex = beat;
        const auto& cell = arpe::RhythmVocabulary::cell(arpe::RhythmVocabulary::choose(request));
        REQUIRE((cell.styleMask & arpe::RhythmStyleBit::ballad) != 0);
    }

    request.style.weights.fill(0.0f);
    CHECK(arpe::RhythmVocabulary::choose(request) == arpe::RhythmVocabulary::kRestCell);
}

TEST_CASE("the choice is a pure function of seed, phrase and beat", "[improv][rhythm]")
{
    arpe::RhythmRequest request;
    request.seed = 5;
    request.phraseIndex = 3;
    request.beatIndex = 11;
    const int first = arpe::RhythmVocabulary::choose(request);
    CHECK(arpe::RhythmVocabulary::choose(request) == first);

    int different = 0;
    for (int beat = 0; beat < 64; ++beat)
    {
        request.beatIndex = beat;
        different += arpe::RhythmVocabulary::choose(request) != first ? 1 : 0;
    }
    CHECK(different > 0);
}

TEST_CASE("repeating the previous cell is favoured when variety is low", "[improv][rhythm]")
{
    const auto repeats = [](float variety) {
        arpe::RhythmRequest request;
        request.variety = variety;
        request.previousCell = 5;
        int count = 0;
        for (int beat = 0; beat < 3000; ++beat)
        {
            request.beatIndex = beat;
            count += arpe::RhythmVocabulary::choose(request) == request.previousCell ? 1 : 0;
        }
        return count;
    };
    CHECK(repeats(0.0f) > repeats(1.0f));
}
