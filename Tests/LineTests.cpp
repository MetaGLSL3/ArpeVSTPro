#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

#include "Core/Improv/LineGenerator.h"
#include "Core/Improv/MelodicDevices.h"
#include "Core/Theory/ChordParser.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::DeviceContext;
using arpe::DevicePitches;

constexpr int kBars = 192;

std::vector<int> toVector(const DevicePitches& pitches)
{
    return {pitches.begin(), pitches.end()};
}

DeviceContext cmaj7ToG7()
{
    DeviceContext context;
    context.target = 71;
    context.scaleMask = arpe::intervalMask({7, 9, 11, 0, 2, 4, 5});
    context.low = 48;
    context.high = 96;
    return context;
}

arpe::PitchClassClasses classesOfCmaj7()
{
    const auto parsed = arpe::ChordParser::parseProgression("Cmaj7");
    const auto chord = parsed.progression.slots[0].chord;
    const arpe::ChordFunction function;
    return arpe::ChordScaleSelector::classify(
        chord, arpe::ChordScaleSelector::select(chord, function, arpe::Key{0, false}, nullptr));
}
}

TEST_CASE("every melodic device produces its exact pitch pattern from Cmaj7 to G7", "[improv][line][devices]")
{
    const auto context = cmaj7ToG7();
    CHECK(toVector(arpe::MelodicDevices::enclosure(context)) == std::vector<int>{72, 70, 71});
    CHECK(toVector(arpe::MelodicDevices::chromaticApproach(context)) == std::vector<int>{70, 71});
    CHECK(toVector(arpe::MelodicDevices::doubleChromatic(context)) == std::vector<int>{69, 70, 71});
    CHECK(toVector(arpe::MelodicDevices::diatonicApproach(context)) == std::vector<int>{69, 71});
    CHECK(toVector(arpe::MelodicDevices::neighbourTurn(context)) == std::vector<int>{72, 71, 69, 71});

    DeviceContext bebop = context;
    bebop.scaleMask = arpe::intervalMask({7, 9, 11, 0, 2, 4, 5, 6});
    CHECK(toVector(arpe::MelodicDevices::bebopRun(bebop, 5)) == std::vector<int>{77, 76, 74, 72, 71});
    CHECK(toVector(arpe::MelodicDevices::bebopRun(bebop, 8)) ==
          std::vector<int>{81, 79, 78, 77, 76, 74, 72, 71});

    CHECK(toVector(arpe::MelodicDevices::arpeggio(11, 2, 5, 9, 71)) == std::vector<int>{71, 74, 77, 81});
    CHECK(toVector(arpe::MelodicDevices::bluesLick(67)) == std::vector<int>{70, 71, 73, 74});

    CHECK(arpe::MelodicDevices::fits(arpe::MelodicDevices::enclosure(context), 48, 96));
    CHECK_FALSE(arpe::MelodicDevices::fits(arpe::MelodicDevices::enclosure(context), 72, 96));
}

TEST_CASE("the line search obeys the interval limits and resolves chromatic notes", "[improv][line]")
{
    const auto classes = classesOfCmaj7();
    std::array<arpe::LineStep, 24> steps{};
    for (std::size_t index = 0; index < steps.size(); ++index)
    {
        steps[index].classes = &classes;
        steps[index].strong = index % 2 == 0;
        steps[index].desired = 72.0 + static_cast<double>(index % 6) * 2.0;
    }

    arpe::LineGenerator generator;
    arpe::LineParameters parameters;
    parameters.low = 55;
    parameters.high = 90;
    parameters.leaps = 0.0;
    parameters.chromatic = 1.0;
    parameters.creativity = 1.0;

    for (std::uint64_t seed = 1; seed <= 60; ++seed)
    {
        arpe::Random random{seed};
        arpe::LineContext context;
        context.startPitch = 64;
        context.endPitch = 67;
        std::array<int, 24> pitches{};
        REQUIRE(generator.generate(parameters, context, steps.data(), 24, random, pitches.data()));

        int previous = context.startPitch;
        for (std::size_t index = 0; index < pitches.size(); ++index)
        {
            REQUIRE(std::abs(pitches[index] - previous) <= 7);
            const auto noteClass = arpe::ChordScaleSelector::classOf(classes, pitches[index]);
            if (steps[index].strong)
                REQUIRE(noteClass != arpe::NoteClass::Avoid);
            if (noteClass == arpe::NoteClass::Chromatic)
            {
                const int next = index + 1 < pitches.size() ? pitches[index + 1] : context.endPitch;
                REQUIRE(std::abs(next - pitches[index]) == 1);
            }
            previous = pitches[index];
        }
        REQUIRE(std::abs(context.endPitch - previous) <= 7);
    }
}

TEST_CASE("the line search favours stepwise resolution into an arriving chord", "[improv][line][harmony]")
{
    const auto parsed = arpe::ChordParser::parseProgression("F7 Cmaj7");
    REQUIRE_FALSE(parsed.error.has_value());
    const auto& progression = parsed.progression;
    const auto fromClasses = arpe::ChordScaleSelector::classify(
        progression.slots[0].chord,
        arpe::ChordScaleSelector::select(progression.slots[0].chord, {}, {5, false}, nullptr));
    const auto arrivalClasses = arpe::ChordScaleSelector::classify(
        progression.slots[1].chord,
        arpe::ChordScaleSelector::select(progression.slots[1].chord, {}, {0, false}, nullptr));
    std::array<arpe::LineStep, 2> steps{};
    steps[0].classes = &fromClasses;
    steps[0].hardMask = static_cast<std::uint16_t>(1u << 3);
    steps[0].strong = true;
    steps[0].desired = 63.0;
    steps[1].classes = &arrivalClasses;
    steps[1].strong = true;
    steps[1].desired = 71.0;
    steps[1].resolutionArrivalMask = static_cast<std::uint16_t>(
        arpe::ChordScaleSelector::guideToneMask(progression.slots[1].chord) |
        arpe::pitchClassMask(progression.slots[1].chord));
    steps[1].chordArrivalMask = steps[1].resolutionArrivalMask;

    arpe::LineGenerator generator;
    arpe::LineParameters parameters;
    parameters.low = 63;
    parameters.high = 71;
    parameters.leaps = 1.0;
    parameters.creativity = 0.0;
    parameters.chromatic = 1.0;
    arpe::LineContext context;
    context.startPitch = 63;
    std::array<int, 2> output{};
    arpe::Random random{3};
    REQUIRE(generator.generate(parameters, context, steps.data(), static_cast<int>(steps.size()), random,
                               output.data()));
    CHECK(output[0] == 63);
    CHECK(output[1] == 64);
}

TEST_CASE("the complete line search preserves fixed anchors and rejects unreachable anchors", "[improv][line]")
{
    const auto classes = classesOfCmaj7();
    arpe::LineGenerator generator;
    arpe::LineParameters parameters;
    parameters.low = 60;
    parameters.high = 84;
    parameters.leaps = 0.0;
    std::array<arpe::LineStep, 5> steps{};
    for (auto& step : steps)
        step.classes = &classes;
    steps[2].fixedPitch = 67;

    arpe::LineContext context;
    context.startPitch = 60;
    std::array<int, 5> output{};
    arpe::Random random{17};
    REQUIRE(generator.generate(parameters, context, steps.data(), static_cast<int>(steps.size()), random,
                               output.data()));
    CHECK(output[2] == 67);
    for (std::size_t index = 1; index < output.size(); ++index)
        CHECK(std::abs(output[index] - output[index - 1]) <= arpe::LineGenerator::kStepLimitWithoutLeaps);

    steps[2].fixedPitch = 84;
    arpe::Random unreachableRandom{17};
    CHECK_FALSE(generator.generate(parameters, context, steps.data(), static_cast<int>(steps.size()),
                                   unreachableRandom, output.data()));

    steps[2].fixedPitch = 90;
    arpe::Random outOfRangeRandom{17};
    CHECK_FALSE(generator.generate(parameters, context, steps.data(), static_cast<int>(steps.size()),
                                   outOfRangeRandom, output.data()));
}

TEST_CASE("the complete line search can weight a motif pitch target", "[improv][line][motif]")
{
    const auto classes = classesOfCmaj7();
    arpe::LineStep step;
    step.classes = &classes;
    step.motifPitch = 76;

    arpe::LineParameters parameters;
    parameters.low = 60;
    parameters.high = 84;
    parameters.weights.harmonicFunction = 0.0;
    parameters.weights.chordGuideArrival = 0.0;
    parameters.weights.voiceLeading = 0.0;
    parameters.weights.resolution = 0.0;
    parameters.weights.metricalPlacement = 0.0;
    parameters.weights.contour = 0.0;
    parameters.weights.motifRelationship = 5.0;
    parameters.weights.registerPosition = 0.0;
    parameters.weights.tensionBudget = 0.0;

    arpe::LineGenerator generator;
    arpe::LineContext context;
    context.startPitch = 72;
    std::array<int, 1> output{};
    arpe::Random random{23};
    REQUIRE(generator.generate(parameters, context, &step, 1, random, output.data()));
    CHECK(output[0] == step.motifPitch);
}

TEST_CASE("strict search rejects chromatic-only candidates and supports a narrow repeated register",
          "[improv][line][safety]")
{
    const auto classes = classesOfCmaj7();
    arpe::LineGenerator generator;
    arpe::LineParameters parameters;
    parameters.low = 60;
    parameters.high = 61;
    parameters.leaps = 0.0;
    parameters.repeatedNotes = true;
    parameters.strict = true;
    std::array<arpe::LineStep, 4> steps{};
    for (auto& step : steps)
    {
        step.classes = &classes;
        step.hardMask = 1u;
    }

    arpe::LineContext context;
    context.startPitch = 60;
    std::array<int, 4> output{};
    arpe::Random random{31};
    REQUIRE(generator.generate(parameters, context, steps.data(), static_cast<int>(steps.size()), random,
                               output.data()));
    CHECK(std::all_of(output.begin(), output.end(), [](int pitch) { return pitch == 60; }));

    arpe::LineStep chromaticOnly;
    chromaticOnly.classes = &classes;
    chromaticOnly.hardMask = static_cast<std::uint16_t>(1u << 1);
    REQUIRE(arpe::ChordScaleSelector::classOf(classes, 61) == arpe::NoteClass::Chromatic);
    parameters.low = 61;
    parameters.high = 61;
    arpe::Random chromaticRandom{31};
    CHECK_FALSE(generator.generate(parameters, context, &chromaticOnly, 1, chromaticRandom, output.data()));
}

TEST_CASE("strict search recovers from a leap when a safe step is available", "[improv][line][safety]")
{
    const auto classes = classesOfCmaj7();
    arpe::LineGenerator generator;
    arpe::LineParameters parameters;
    parameters.low = 60;
    parameters.high = 84;
    parameters.strict = true;
    std::array<arpe::LineStep, 2> steps{};
    for (auto& step : steps)
        step.classes = &classes;
    steps[0].fixedPitch = 69;

    arpe::LineContext context;
    context.startPitch = 60;
    arpe::Random random{41};
    std::array<int, 2> output{};
    REQUIRE(generator.generate(parameters, context, steps.data(), static_cast<int>(steps.size()), random,
                               output.data()));
    CHECK(output[0] - context.startPitch > 5);
    CHECK(output[1] < output[0]);
    CHECK(output[0] - output[1] <= 2);
}

TEST_CASE("a creativity of zero picks the cheapest path", "[improv][line]")
{
    const auto classes = classesOfCmaj7();
    std::array<arpe::LineStep, 8> steps{};
    for (std::size_t index = 0; index < steps.size(); ++index)
    {
        steps[index].classes = &classes;
        steps[index].strong = index % 2 == 0;
        steps[index].desired = 70.0;
    }

    arpe::LineGenerator generator;
    arpe::LineParameters parameters;
    parameters.low = 60;
    parameters.high = 84;
    parameters.creativity = 0.0;

    std::map<std::vector<int>, int> counts;
    for (std::uint64_t seed = 1; seed <= 200; ++seed)
    {
        arpe::Random random{seed};
        std::array<int, 8> pitches{};
        REQUIRE(generator.generate(parameters, arpe::LineContext{}, steps.data(), 8, random, pitches.data()));
        ++counts[std::vector<int>(pitches.begin(), pitches.end())];
    }
    parameters.creativity = 1.0;
    std::map<std::vector<int>, int> varied;
    for (std::uint64_t seed = 1; seed <= 200; ++seed)
    {
        arpe::Random random{seed};
        std::array<int, 8> pitches{};
        REQUIRE(generator.generate(parameters, arpe::LineContext{}, steps.data(), 8, random, pitches.data()));
        ++varied[std::vector<int>(pitches.begin(), pitches.end())];
    }
    const auto share = [](const std::map<std::vector<int>, int>& values) {
        int best = 0;
        for (const auto& entry : values)
            best = std::max(best, entry.second);
        return best;
    };
    CHECK(share(counts) > share(varied));
    CHECK(counts.size() <= static_cast<std::size_t>(arpe::kBestPaths));
}

TEST_CASE("the corpus keeps chord tones on strong onsets and resolves every chromatic note", "[improv][line]")
{
    int strong = 0;
    int strongChord = 0;
    int unresolved = 0;
    int leaps = 0;
    int recovered = 0;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request();
        request.settings.chromatic = 1.0f;
        request.settings.creativity = 1.0f;
        for (std::uint64_t seed = 1; seed <= 3; ++seed)
        {
            request.settings.seed = seed;
            const auto stats = arpetest::measure(package, request, kBars);
            strong += stats.strongNotes;
            strongChord += stats.strongChordTones;
            unresolved += stats.unresolved;
            leaps += stats.leaps;
            recovered += stats.recovered;
        }
    }

    REQUIRE(strong > 500);
    INFO("strong " << strong << " chord " << strongChord << " leaps " << leaps << " recovered " << recovered);
    CHECK(static_cast<double>(strongChord) >= 0.75 * strong);
    CHECK(unresolved == 0);
    REQUIRE(leaps > 20);
    CHECK(static_cast<double>(recovered) >= 0.85 * leaps);
}

TEST_CASE("the leaps parameter widens the intervals", "[improv][line]")
{
    int none = 0;
    int all = 0;
    int allIntervals = 0;
    int noneWide = 0;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request();
        request.settings.leaps = 0.0f;
        const auto narrow = arpetest::measure(package, request, kBars);
        request.settings.leaps = 1.0f;
        const auto wide = arpetest::measure(package, request, kBars);
        none += narrow.widerThanFive;
        noneWide += narrow.widerThanSeven;
        all += wide.widerThanFive;
        allIntervals += wide.intervals;
    }
    INFO("narrow " << none << " beyond seven " << noneWide << " wide " << all << " of " << allIntervals);
    CHECK(all >= allIntervals / 10);
    CHECK(all > none);
    CHECK(noneWide == 0);
}
