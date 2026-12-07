#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "Core/Improv/PhraseStyle.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::ImprovStyle;

constexpr double kEpsilon = 1.0e-9;

double share(int part, int whole)
{
    return whole == 0 ? 0.0 : static_cast<double>(part) / whole;
}

struct StyleFeatures
{
    std::array<int, arpe::kContourCount> contours{};
    int notes = 0;
    int bars = 0;
    int strongNotes = 0;
    int stableStrongNotes = 0;
    int offbeatNotes = 0;
    int ghosts = 0;
    int lineIntervals = 0;
    int chromaticNotes = 0;
    int phrases = 0;
    double length = 0.0;
    double velocity = 0.0;
    double interval = 0.0;
    double range = 0.0;
};

StyleFeatures featuresFor(ImprovStyle style)
{
    constexpr int kBars = 32;
    constexpr std::uint64_t kSeeds = 32;
    StyleFeatures features;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request(style);
        request.settings = arpe::resolveStyleDefaults(request.settings, request.style);
        for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
        {
            request.settings.seed = seed;
            features.bars += kBars;
            for (const auto& plan : arpetest::planBars(request, kBars))
            {
                int phraseLow = 127;
                int phraseHigh = 0;
                ++features.phrases;
                ++features.contours[static_cast<std::size_t>(plan.contour)];
                for (std::size_t index = 0; index < plan.notes.size(); ++index)
                {
                    const auto& note = plan.notes[index];
                    const auto classes = package.classesAt(note.ppq, style == ImprovStyle::Blues);
                    const auto noteClass = arpe::ChordScaleSelector::classOf(classes, note.note);
                    ++features.notes;
                    features.length += note.length;
                    features.velocity += note.velocity;
                    features.ghosts += note.ghost ? 1 : 0;
                    features.chromaticNotes += noteClass == arpe::NoteClass::Chromatic ? 1 : 0;
                    features.offbeatNotes +=
                        request.settings.meter.metricWeight(note.ppq) < arpe::Meter::kBeatWeight - kEpsilon ? 1 : 0;
                    if (request.settings.meter.metricWeight(note.ppq) >= arpe::Meter::kBeatWeight - kEpsilon)
                    {
                        ++features.strongNotes;
                        features.stableStrongNotes +=
                            noteClass == arpe::NoteClass::ChordTone || noteClass == arpe::NoteClass::GuideTone ? 1 : 0;
                    }
                    phraseLow = std::min<int>(phraseLow, note.note);
                    phraseHigh = std::max<int>(phraseHigh, note.note);

                    if (index == 0 || !note.line || !plan.notes[index - 1].line)
                        continue;
                    const int move = static_cast<int>(note.note) - plan.notes[index - 1].note;
                    ++features.lineIntervals;
                    features.interval += std::abs(move);
                }
                if (plan.notes.size() > 0)
                    features.range += phraseHigh - phraseLow;
            }
        }
    }
    return features;
}

double rangeOf(const std::array<double, arpe::kImprovStyleCount>& values)
{
    const auto [minimum, maximum] = std::minmax_element(values.begin(), values.end());
    return *maximum - *minimum;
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

TEST_CASE("all styles differ measurably in rhythm, melody and expression", "[improv][style][quality]")
{
    std::array<StyleFeatures, arpe::kImprovStyleCount> features{};
    std::array<double, arpe::kImprovStyleCount> notesPerBar{};
    std::array<double, arpe::kImprovStyleCount> offbeatShare{};
    std::array<double, arpe::kImprovStyleCount> intervalSize{};
    std::array<double, arpe::kImprovStyleCount> meanPhraseRange{};
    std::array<double, arpe::kImprovStyleCount> meanLength{};
    std::array<double, arpe::kImprovStyleCount> meanVelocity{};
    std::array<double, arpe::kImprovStyleCount> ghostShare{};
    std::array<double, arpe::kImprovStyleCount> chromaticShare{};

    for (int index = 0; index < arpe::kImprovStyleCount; ++index)
    {
        const auto style = static_cast<ImprovStyle>(index);
        features[static_cast<std::size_t>(index)] = featuresFor(style);
        const auto& current = features[static_cast<std::size_t>(index)];
        INFO("style " << index << " notes/bar " << share(current.notes, current.bars) << " offbeat "
                      << share(current.offbeatNotes, current.notes) << " interval "
                      << (current.lineIntervals > 0 ? current.interval / current.lineIntervals : 0.0)
                      << " length " << (current.notes > 0 ? current.length / current.notes : 0.0)
                      << " ghosts " << share(current.ghosts, current.notes));
        REQUIRE(current.notes > 100);
        REQUIRE(current.strongNotes > 0);
        CHECK(share(current.stableStrongNotes, current.strongNotes) >= 0.75);
        notesPerBar[static_cast<std::size_t>(index)] = share(current.notes, current.bars);
        offbeatShare[static_cast<std::size_t>(index)] = share(current.offbeatNotes, current.notes);
        intervalSize[static_cast<std::size_t>(index)] =
            current.lineIntervals > 0 ? current.interval / current.lineIntervals : 0.0;
        meanPhraseRange[static_cast<std::size_t>(index)] =
            current.phrases > 0 ? current.range / current.phrases : 0.0;
        meanLength[static_cast<std::size_t>(index)] =
            current.notes > 0 ? current.length / current.notes : 0.0;
        meanVelocity[static_cast<std::size_t>(index)] =
            current.notes > 0 ? current.velocity / current.notes : 0.0;
        ghostShare[static_cast<std::size_t>(index)] = share(current.ghosts, current.notes);
        chromaticShare[static_cast<std::size_t>(index)] = share(current.chromaticNotes, current.notes);

        const auto profile = arpe::styleProfile(style);
        double totalContourWeight = 0.0;
        for (const float weight : profile.contourWeights)
            totalContourWeight += std::max(weight, 0.0f);
        REQUIRE(totalContourWeight > 0.0);
        for (int contour = 0; contour < arpe::kContourCount; ++contour)
        {
            const double expected =
                std::max(profile.contourWeights[static_cast<std::size_t>(contour)], 0.0f) / totalContourWeight;
            const double observed =
                share(current.contours[static_cast<std::size_t>(contour)], current.phrases);
            INFO("contour " << contour << " expected " << expected << " observed " << observed);
            CHECK(std::abs(expected - observed) < 0.06);
        }
    }

    const int rhythmFamilies =
        (rangeOf(notesPerBar) >= 0.5 ? 1 : 0) + (rangeOf(offbeatShare) >= 0.05 ? 1 : 0);
    const int melodicFamilies =
        (rangeOf(intervalSize) >= 0.25 ? 1 : 0) + (rangeOf(meanPhraseRange) >= 1.0 ? 1 : 0);
    const int expressionFamilies =
        (rangeOf(meanLength) >= 0.1 ? 1 : 0) + (rangeOf(meanVelocity) >= 3.0 ? 1 : 0) +
        (rangeOf(ghostShare) >= 0.05 ? 1 : 0);
    const int ornamentFamilies = rangeOf(chromaticShare) >= 0.05 ? 1 : 0;
    INFO("family spreads: rhythm " << rhythmFamilies << " melody " << melodicFamilies << " expression "
                                   << expressionFamilies << " ornament " << ornamentFamilies);
    CHECK(rhythmFamilies >= 2);
    CHECK(melodicFamilies >= 1);
    CHECK(expressionFamilies >= 1);
    CHECK(ornamentFamilies == 1);
}

namespace
{
struct IntervalCounts
{
    int intervals = 0;
    int repeated = 0;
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
                    counts.repeated += size == 0 ? 1 : 0;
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

TEST_CASE("repeated-note styles repeat more when their profile enables it", "[improv][style]")
{
    auto request = styleRequest(ImprovStyle::Funk);
    const auto profile = countIntervals(request);
    request.style.repeatedNotes = false;
    const auto withoutRepeats = countIntervals(request);
    REQUIRE(profile.intervals > 100);
    INFO("profile " << share(profile.repeated, profile.intervals) << " without "
                    << share(withoutRepeats.repeated, withoutRepeats.intervals));
    CHECK(share(profile.repeated, profile.intervals) > share(withoutRepeats.repeated, withoutRepeats.intervals));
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
