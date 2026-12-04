#include <catch2/catch_test_macros.hpp>

#include "Core/Improv/PhraseStyle.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::ImprovStyle;

constexpr double kEpsilon = 1.0e-9;

double share(int part, int whole)
{
    return whole == 0 ? 0.0 : static_cast<double>(part) / whole;
}
}

TEST_CASE("every style row is a distinct valid profile", "[improv][style]")
{
    for (int index = 0; index < arpe::kImprovStyleCount; ++index)
    {
        const auto profile = arpe::styleProfile(static_cast<ImprovStyle>(index));
        CHECK(profile.style == static_cast<ImprovStyle>(index));
        CHECK(profile.pickupProbability >= 0.0f);
        CHECK(profile.pickupProbability <= 1.0f);
        CHECK(profile.bandWidthMinimum <= profile.bandWidthMaximum);
        CHECK(profile.densityScale > 0.0f);
        CHECK(profile.rhythm.allowedMask != 0);

        for (int other = index + 1; other < arpe::kImprovStyleCount; ++other)
            CHECK_FALSE(profile == arpe::styleProfile(static_cast<ImprovStyle>(other)));
    }

    CHECK(arpe::styleProfile(ImprovStyle::Bebop).swing == 0.6f);
    CHECK(arpe::styleProfile(ImprovStyle::LoFi).swing == 0.55f);
    CHECK(arpe::styleProfile(ImprovStyle::Blues).motifBias == 0.3f);
    CHECK(arpe::styleProfile(ImprovStyle::Funk).repeatedNotes);
    CHECK(arpe::styleProfile(ImprovStyle::Pop).bandWidthMaximum == 12);
}

TEST_CASE("bebop plays eighth lines with chromatic approach notes", "[improv][style]")
{
    const auto stats = arpetest::corpusStats(ImprovStyle::Bebop, arpetest::corpusProgressions());
    INFO("eighths " << share(stats.eighthOnsets, stats.notes) << " chromatic " << share(stats.chromatic, stats.notes));
    CHECK(share(stats.eighthOnsets, stats.notes) >= 0.6);
    CHECK(share(stats.chromatic, stats.notes) >= 0.08);
}

TEST_CASE("a ballad holds its notes for at least a beat on average", "[improv][style]")
{
    const auto stats = arpetest::corpusStats(ImprovStyle::Ballad, arpetest::corpusProgressions());
    REQUIRE(stats.notes > 100);
    INFO("mean length " << stats.lengthSum / stats.notes);
    CHECK(stats.lengthSum / stats.notes >= 1.0 - kEpsilon);
}

TEST_CASE("the blues uses blue notes over its dominants", "[improv][style]")
{
    const auto stats = arpetest::corpusStats(ImprovStyle::Blues, {arpetest::corpusProgressions()[4]}, 192, true);
    REQUIRE(stats.dominantNotes > 200);
    INFO("blue " << share(stats.blueOnDominants, stats.dominantNotes));
    CHECK(share(stats.blueOnDominants, stats.dominantNotes) >= 0.05);
}

TEST_CASE("funk plays sixteenths and ghost notes", "[improv][style]")
{
    const auto stats = arpetest::corpusStats(ImprovStyle::Funk, arpetest::corpusProgressions());
    INFO("sixteenths " << share(stats.sixteenthOnsets, stats.notes) << " ghosts " << share(stats.ghosts, stats.notes));
    CHECK(share(stats.sixteenthOnsets, stats.notes) >= 0.5);
    CHECK(share(stats.ghosts, stats.notes) >= 0.1);
}

TEST_CASE("pop stays diatonic inside a singable range", "[improv][style]")
{
    const auto stats = arpetest::corpusStats(ImprovStyle::Pop, arpetest::diatonicProgressions());
    REQUIRE(stats.notes > 200);
    CHECK(stats.outOfKey == 0);
    CHECK(stats.maxPhraseRange <= 14);
}

TEST_CASE("ambient is very sparse", "[improv][style]")
{
    const auto stats = arpetest::corpusStats(ImprovStyle::Ambient, arpetest::corpusProgressions());
    REQUIRE(stats.notes > 30);
    const double perBar = static_cast<double>(stats.notes) / stats.onsetsInBars;
    INFO("per bar " << perBar);
    CHECK(perBar <= 3.0);
}

TEST_CASE("every style keeps the global line quality", "[improv][style]")
{
    for (int index = 0; index < arpe::kImprovStyleCount; ++index)
    {
        const auto style = static_cast<ImprovStyle>(index);
        const auto stats = arpetest::corpusStats(style, arpetest::corpusProgressions(), 192, style == ImprovStyle::Blues);
        INFO("style " << index << " notes " << stats.notes);
        REQUIRE(stats.strongNotes > 20);
        CHECK(share(stats.strongChordTones, stats.strongNotes) >= 0.75);
        CHECK(stats.unresolved == 0);
        if (stats.leaps >= 20)
            CHECK(share(stats.recovered, stats.leaps) >= 0.85);
    }
}

namespace
{
struct IntervalCounts
{
    int intervals = 0;
    int fourths = 0;
    int octaves = 0;
    int notes = 0;
    int ninths = 0;
};

IntervalCounts countIntervals(const arpe::PhraseRequest& base)
{
    IntervalCounts counts;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request(base.settings.style);
        request.style = base.style;
        for (std::uint64_t seed = 1; seed <= 3; ++seed)
        {
            request.settings.seed = seed;
            for (const auto& plan : arpetest::planBars(request, 192))
                for (std::size_t index = 0; index < plan.notes.size(); ++index)
                {
                    const auto& note = plan.notes[index];
                    ++counts.notes;
                    counts.ninths += (note.note + 12 - package.chordAt(note.ppq).root) % 12 == 2 ? 1 : 0;
                    if (index == 0 || !note.line || !plan.notes[index - 1].line)
                        continue;
                    const int size = std::abs(static_cast<int>(note.note) - plan.notes[index - 1].note);
                    ++counts.intervals;
                    counts.fourths += size == 5 ? 1 : 0;
                    counts.octaves += size == 12 ? 1 : 0;
                }
        }
    }
    return counts;
}

arpe::PhraseRequest styleRequest(ImprovStyle style)
{
    arpe::PhraseRequest request;
    request.settings.style = style;
    request.style = arpe::styleProfile(style);
    return request;
}
}

TEST_CASE("modal lines favour fourths", "[improv][style]")
{
    auto request = styleRequest(ImprovStyle::Modal);
    const auto modal = countIntervals(request);
    request.style.fourthReward = 0.0f;
    const auto plain = countIntervals(request);
    INFO("modal " << modal.fourths << "/" << modal.intervals << " plain " << plain.fourths << "/" << plain.intervals);
    REQUIRE(modal.intervals > 500);
    CHECK(share(modal.fourths, modal.intervals) >= 1.5 * share(plain.fourths, plain.intervals));
}

TEST_CASE("cinematic lines may leap an octave", "[improv][style]")
{
    auto request = styleRequest(ImprovStyle::Cinematic);
    request.settings.leaps = 1.0f;
    const auto cinematic = countIntervals(request);
    request.style.octaveLeaps = false;
    const auto plain = countIntervals(request);
    INFO("cinematic " << cinematic.octaves << " plain " << plain.octaves);
    CHECK(cinematic.octaves > 0);
    CHECK(plain.octaves == 0);
}

TEST_CASE("lo-fi lines favour ninths", "[improv][style]")
{
    auto request = styleRequest(ImprovStyle::LoFi);
    const auto loFi = countIntervals(request);
    request.style.ninthReward = 0.0f;
    const auto plain = countIntervals(request);
    INFO("lo-fi " << loFi.ninths << "/" << loFi.notes << " plain " << plain.ninths << "/" << plain.notes);
    REQUIRE(loFi.notes > 200);
    CHECK(share(loFi.ninths, loFi.notes) >= 1.3 * share(plain.ninths, plain.notes));
}

TEST_CASE("style defaults fill swing, feel and phrase length", "[improv][style]")
{
    arpe::ImprovSettings settings;
    settings.phraseBars = 8;
    settings.swing = 0.0;
    settings.feelMilliseconds = 0.0f;

    const auto bebop = arpe::resolveStyleDefaults(settings, arpe::styleProfile(ImprovStyle::Bebop));
    CHECK(bebop.swing == static_cast<double>(0.6f));
    CHECK(bebop.feelMilliseconds == 0.0f);
    CHECK(bebop.phraseBars == 8);

    const auto modal = arpe::resolveStyleDefaults(settings, arpe::styleProfile(ImprovStyle::Modal));
    CHECK(modal.phraseBars == 8);
    CHECK(modal.swing == 0.0);

    const auto loFi = arpe::resolveStyleDefaults(settings, arpe::styleProfile(ImprovStyle::LoFi));
    CHECK(loFi.phraseBars == 7);
    CHECK(loFi.feelMilliseconds == 8.0f);
    CHECK(loFi.swing == static_cast<double>(0.55f));

    settings.swing = 0.2;
    settings.feelMilliseconds = -5.0f;
    settings.phraseBars = 1;
    const auto user = arpe::resolveStyleDefaults(settings, arpe::styleProfile(ImprovStyle::LoFi));
    CHECK(user.swing == 0.2);
    CHECK(user.feelMilliseconds == -5.0f);
    CHECK(user.phraseBars == 1);
    CHECK(arpe::resolveStyleDefaults(settings, arpe::styleProfile(ImprovStyle::Modal)).phraseBars == 2);
}
