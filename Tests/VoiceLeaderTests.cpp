#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "Core/Harmony/VoiceLeader.h"
#include "Core/Random.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/Note.h"

namespace
{
constexpr int kTestLow = 36;
constexpr int kTestHigh = 96;

arpe::Chord chordOf(std::string_view text)
{
    const auto slot = arpe::ChordParser::parseChordSlot(text);
    REQUIRE(slot.has_value());
    return slot->chord;
}

arpe::Voicing voicingOf(std::initializer_list<int> notes)
{
    arpe::Voicing voicing;
    for (const int note : notes)
        voicing.push_back(note);
    return voicing;
}

std::vector<int> toVector(const arpe::Voicing& voicing)
{
    return {voicing.begin(), voicing.end()};
}

arpe::VoiceLeadingRequest makeRequest(const arpe::Voicing& source, std::string_view from, std::string_view to,
                                      arpe::LeadingMode mode, float temperature = 1.0f, std::uint64_t seed = 1)
{
    return {source, chordOf(from), chordOf(to), kTestLow, kTestHigh, mode, temperature, seed};
}

bool hasPitchClass(unsigned mask, int note)
{
    return (mask >> arpe::pitchClassOf(note) & 1u) != 0;
}

std::vector<int> candidatesOf(const arpe::VoiceLeadingRequest& request, int source)
{
    const unsigned chordMask = arpe::pitchClassMask(request.to);
    std::vector<int> candidates;

    for (int note = std::max(request.low, source - 12); note <= std::min(request.high, source + 12); ++note)
        if (hasPitchClass(chordMask, note))
            candidates.push_back(note);

    if (!candidates.empty())
        return candidates;

    int nearest = std::numeric_limits<int>::max();
    for (int note = request.low; note <= request.high; ++note)
        if (hasPitchClass(chordMask, note))
            nearest = std::min(nearest, std::abs(note - source));

    for (int note = request.low; note <= request.high; ++note)
        if (hasPitchClass(chordMask, note) && std::abs(note - source) == nearest)
            candidates.push_back(note);

    return candidates;
}

struct BruteForceSolution
{
    std::vector<int> target;
    float cost;
};

class BruteForceLeader
{
public:
    explicit BruteForceLeader(const arpe::VoiceLeadingRequest& request) : request(request)
    {
        for (const int source : request.source)
            candidates.push_back(candidatesOf(request, source));
    }

    std::optional<BruteForceSolution> solve()
    {
        const auto required = arpe::requiredTones(request.to);
        const int coverable = std::min(static_cast<int>(request.source.size()), static_cast<int>(required.size()));

        for (int covered = coverable; covered >= 0; --covered)
        {
            requiredPitchClasses.assign(required.begin(), required.begin() + covered);
            best.reset();
            current.clear();
            search(0);
            if (best)
                return best;
        }
        return std::nullopt;
    }

private:
    void search(std::size_t voice)
    {
        if (voice == candidates.size())
        {
            evaluate();
            return;
        }

        for (const int note : candidates[voice])
        {
            if (!current.empty() && note <= current.back())
                continue;
            current.push_back(note);
            search(voice + 1);
            current.pop_back();
        }
    }

    void evaluate()
    {
        for (const int pitchClass : requiredPitchClasses)
            if (std::none_of(current.begin(), current.end(),
                             [pitchClass](int note) { return arpe::pitchClassOf(note) == pitchClass; }))
                return;

        arpe::Voicing target;
        for (const int note : current)
            target.push_back(note);

        const float cost = arpe::VoiceLeader::transitionCost(request, target);
        if (!best || cost < best->cost)
            best = BruteForceSolution{current, cost};
    }

    const arpe::VoiceLeadingRequest& request;
    std::vector<std::vector<int>> candidates;
    std::vector<int> requiredPitchClasses;
    std::vector<int> current;
    std::optional<BruteForceSolution> best;
};

arpe::Chord randomChord(arpe::Random& random)
{
    return {static_cast<std::uint8_t>(random.nextInt(arpe::kPitchClasses)),
            static_cast<std::uint8_t>(random.nextInt(arpe::kPitchClasses)),
            static_cast<arpe::ChordQuality>(random.nextInt(arpe::kChordQualityCount))};
}

arpe::Voicing randomAscendingVoicing(arpe::Random& random, int voices, int low, int high)
{
    std::vector<int> notes;
    while (static_cast<int>(notes.size()) < voices)
    {
        const int note = low + random.nextInt(high - low + 1);
        if (std::find(notes.begin(), notes.end(), note) == notes.end())
            notes.push_back(note);
    }
    std::sort(notes.begin(), notes.end());

    arpe::Voicing voicing;
    for (const int note : notes)
        voicing.push_back(note);
    return voicing;
}
}

TEST_CASE("proximity leads Dm7 to G7", "[voiceleader]")
{
    auto leader = std::make_unique<arpe::VoiceLeader>();
    const auto result =
        leader->solve(makeRequest(voicingOf({62, 65, 69, 72}), "Dm7", "G7", arpe::LeadingMode::Proximity));

    CHECK(toVector(result.target) == std::vector<int>{62, 65, 67, 71});
    CHECK(result.cost == 3.0f);
}

TEST_CASE("proximity leads G7 to Cmaj7", "[voiceleader]")
{
    auto leader = std::make_unique<arpe::VoiceLeader>();
    const auto result =
        leader->solve(makeRequest(voicingOf({62, 65, 67, 71}), "G7", "Cmaj7", arpe::LeadingMode::Proximity));

    CHECK(toVector(result.target) == std::vector<int>{60, 64, 67, 71});
    CHECK(result.cost == 3.0f);
}

TEST_CASE("resolution rules resolve G7 to C", "[voiceleader]")
{
    auto leader = std::make_unique<arpe::VoiceLeader>();
    const auto result =
        leader->solve(makeRequest(voicingOf({62, 65, 67, 71}), "G7", "C", arpe::LeadingMode::ResolutionRules));

    CHECK(toVector(result.target) == std::vector<int>{60, 64, 67, 72});
}

TEST_CASE("initial voicing is ascending, compact and centred", "[voiceleader]")
{
    for (int quality = 0; quality < arpe::kChordQualityCount; ++quality)
    {
        for (int voices = arpe::kMinVoices; voices <= arpe::kMaxVoices; ++voices)
        {
            const arpe::Chord chord{2, 2, static_cast<arpe::ChordQuality>(quality)};
            const auto voicing = arpe::VoiceLeader::initialVoicing(chord, voices, arpe::kDefaultLowNote,
                                                                   arpe::kDefaultHighNote);
            const auto required = arpe::requiredTones(chord);

            INFO("quality " << quality << " voices " << voices);
            REQUIRE(static_cast<int>(voicing.size()) == voices);
            CHECK(voicing[0] >= 0);
            CHECK(voicing[voicing.size() - 1] <= 127);

            for (std::size_t voice = 1; voice < voicing.size(); ++voice)
            {
                CHECK(voicing[voice] > voicing[voice - 1]);
                CHECK(voicing[voice] - voicing[voice - 1] <= 12);
            }

            const auto covered = std::min(static_cast<std::size_t>(voices), required.size());
            for (std::size_t tone = 0; tone < covered; ++tone)
                CHECK(std::any_of(voicing.begin(), voicing.end(),
                                  [&](int note) { return arpe::pitchClassOf(note) == required[tone]; }));
        }
    }
}

TEST_CASE("initial voicing doubles root then fifth when it fits", "[voiceleader]")
{
    const auto voicing = arpe::VoiceLeader::initialVoicing(chordOf("C"), 5, arpe::kDefaultLowNote,
                                                           arpe::kDefaultHighNote);
    const auto count = [&voicing](int pitchClass) {
        return std::count_if(voicing.begin(), voicing.end(),
                             [pitchClass](int note) { return arpe::pitchClassOf(note) == pitchClass; });
    };

    REQUIRE(voicing.size() == 5);
    CHECK(count(0) == 2);
    CHECK(count(4) == 1);
    CHECK(count(7) == 2);
    CHECK(voicing[0] >= arpe::kDefaultLowNote);
    CHECK(voicing[4] <= arpe::kDefaultHighNote);
}

TEST_CASE("initial voicing cycles every required tone when root and fifth do not fit", "[voiceleader]")
{
    const auto voicing = arpe::VoiceLeader::initialVoicing(chordOf("D"), arpe::kMaxVoices, arpe::kDefaultLowNote,
                                                           arpe::kDefaultHighNote);

    REQUIRE(static_cast<int>(voicing.size()) == arpe::kMaxVoices);
    CHECK(voicing[0] >= arpe::kDefaultLowNote);
    CHECK(voicing[voicing.size() - 1] <= arpe::kDefaultHighNote);
    CHECK(std::count_if(voicing.begin(), voicing.end(), [](int note) { return arpe::pitchClassOf(note) == 6; }) == 3);
}

TEST_CASE("initial voicing widens the range by octaves as a last resort", "[voiceleader]")
{
    const auto voicing = arpe::VoiceLeader::initialVoicing(chordOf("D"), arpe::kMaxVoices, 60, 84);

    REQUIRE(static_cast<int>(voicing.size()) == arpe::kMaxVoices);
    CHECK(voicing[0] >= 48);
    CHECK(voicing[voicing.size() - 1] <= 96);
    CHECK((voicing[0] < 60 || voicing[voicing.size() - 1] > 84));
}

TEST_CASE("dynamic programming matches an exhaustive search", "[voiceleader]")
{
    auto leader = std::make_unique<arpe::VoiceLeader>();
    arpe::Random random{2026};
    int mismatches = 0;

    for (int request = 0; request < 2000; ++request)
    {
        const int voices = 3 + request % 2;
        const int low = 36 + random.nextInt(13);
        const int high = low + 24 + random.nextInt(25);
        const arpe::Chord from = randomChord(random);
        const arpe::Chord to = randomChord(random);
        const bool useInitialVoicing = random.nextInt(2) == 0;
        const arpe::Voicing source = useInitialVoicing ? arpe::VoiceLeader::initialVoicing(from, voices, low, high)
                                                       : randomAscendingVoicing(random, voices, low, high);

        for (const auto mode : {arpe::LeadingMode::Proximity, arpe::LeadingMode::ResolutionRules})
        {
            const arpe::VoiceLeadingRequest leadingRequest{source, from, to, low, high, mode, 1.0f, 1};
            const auto solved = leader->solve(leadingRequest);
            const auto expected = BruteForceLeader(leadingRequest).solve();

            const bool same = expected.has_value()
                                  ? toVector(solved.target) == expected->target && solved.cost == expected->cost
                                  : toVector(solved.target) ==
                                        toVector(arpe::VoiceLeader::initialVoicing(to, voices, low, high));
            if (!same)
            {
                ++mismatches;
                UNSCOPED_INFO("request " << request << " mode " << static_cast<int>(mode));
            }
        }
    }

    CHECK(mismatches == 0);
}

TEST_CASE("probabilistic leading at low temperature finds the optimum", "[voiceleader]")
{
    auto leader = std::make_unique<arpe::VoiceLeader>();
    const auto source = voicingOf({62, 65, 69, 72});
    const auto optimum = leader->solve(makeRequest(source, "Dm7", "G7", arpe::LeadingMode::ResolutionRules));

    int matches = 0;
    for (std::uint64_t seed = 0; seed < 1000; ++seed)
    {
        const auto sampled =
            leader->solve(makeRequest(source, "Dm7", "G7", arpe::LeadingMode::Probabilistic, 0.1f, seed));
        matches += toVector(sampled.target) == toVector(optimum.target) ? 1 : 0;
    }

    CHECK(matches >= 990);
}

TEST_CASE("probabilistic leading repeats with the same seed", "[voiceleader]")
{
    auto first = std::make_unique<arpe::VoiceLeader>();
    auto second = std::make_unique<arpe::VoiceLeader>();
    const auto source = voicingOf({48, 55, 62, 65, 69, 72});
    bool variesWithSeed = false;
    std::vector<int> firstSeedResult;

    for (std::uint64_t seed = 0; seed < 200; ++seed)
    {
        const auto request = makeRequest(source, "Dm7", "G7alt", arpe::LeadingMode::Probabilistic, 4.0f, seed);
        const auto a = first->solve(request);
        const auto b = second->solve(request);
        const auto again = first->solve(request);

        REQUIRE(toVector(a.target) == toVector(b.target));
        REQUIRE(toVector(a.target) == toVector(again.target));

        if (seed == 0)
            firstSeedResult = toVector(a.target);
        variesWithSeed = variesWithSeed || toVector(a.target) != firstSeedResult;
    }

    CHECK(variesWithSeed);
}

TEST_CASE("worst case solves in under one millisecond", "[voiceleader][benchmark]")
{
    auto leader = std::make_unique<arpe::VoiceLeader>();
    const arpe::Voicing source =
        arpe::VoiceLeader::initialVoicing(chordOf("Fmaj7#11"), arpe::kMaxVoices, kTestLow, kTestHigh);
    REQUIRE(static_cast<int>(source.size()) == arpe::kMaxVoices);

    for (const auto mode :
         {arpe::LeadingMode::Proximity, arpe::LeadingMode::ResolutionRules, arpe::LeadingMode::Probabilistic})
    {
        constexpr int kRuns = 200;
        const auto request = makeRequest(source, "Fmaj7#11", "Db7b9", mode, 1.0f, 7);
        leader->solve(request);

        const auto start = std::chrono::steady_clock::now();
        for (int run = 0; run < kRuns; ++run)
            REQUIRE(static_cast<int>(leader->solve(request).target.size()) == arpe::kMaxVoices);
        const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);

        const double averageMilliseconds = elapsed.count() / kRuns;
        INFO("mode " << static_cast<int>(mode) << " average " << averageMilliseconds << " ms");
        CHECK(averageMilliseconds < 1.0);
    }
}
