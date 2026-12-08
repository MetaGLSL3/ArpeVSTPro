#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "CorpusLoader.h"
#include "QualityHarness.h"

namespace
{
using arpe::ImprovSafety;
using arpe::ImprovSettings;
using arpe::ImprovStyle;

constexpr int kBars = 64;
constexpr std::size_t kCorpusStride = 4;
constexpr std::uint64_t kSeed = 1;
constexpr int kTicksPerBeat = 24;
constexpr int kTicksPerEighth = kTicksPerBeat / 2;

struct Features
{
    double onsets = 0.0;
    double silence = 0.0;
    double phrases = 0.0;
    double offGrid = 0.0;
    double nonChordTones = 0.0;
    double approaches = 0.0;
    double meanInterval = 0.0;
    double motifRecurrence = 0.0;
    double registerSpan = 0.0;
    double barRhythms = 0.0;
    std::vector<int> pitches;
    std::vector<double> positions;
};

Features featuresWith(const std::function<void(ImprovSettings&)>& change)
{
    const auto corpus = arpe::testing::loadCorpus();
    Features features;
    int renders = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (std::size_t index = 0; index < corpus.size(); index += kCorpusStride)
        {
            const auto& entry = corpus[index];
            auto request = arpe::testing::qualityRequest(*entry.data, static_cast<ImprovStyle>(style), kSeed,
                                                         entry.meter, ImprovSafety::ResolvedChromatic);
            change(request.settings);
            const auto line = arpe::testing::renderLine(request, kBars);

            arpe::MetricWindow window;
            window.endPpq = request.settings.meter.barStart(kBars);
            window.low = request.settings.low;
            window.high = request.settings.high;
            window.meter = request.settings.meter;
            const auto report =
                arpe::ImprovMetrics::analyse(line.notes.data(), line.notes.size(), *request.source, window);
            const auto totals = arpe::testing::measureLine(line, request, kBars);

            std::set<std::pair<std::int64_t, int>> onsetsByBar;
            int offGrid = 0;
            int outside = 0;
            for (const auto& note : line.notes)
            {
                const auto bar = request.settings.meter.barIndex(note.ppq);
                const auto tick = static_cast<int>(
                    std::lround(request.settings.meter.positionInBar(note.ppq) * kTicksPerBeat));
                onsetsByBar.emplace(bar, tick);
                offGrid += tick % kTicksPerEighth != 0 || tick % kTicksPerBeat != 0 ? 1 : 0;
                outside += arpe::testing::soundsChordTone(request.source->progression, note.ppq, note.pitch) ? 0 : 1;
                features.pitches.push_back(note.pitch);
                features.positions.push_back(note.ppq);
            }
            std::set<std::vector<int>> rhythms;
            std::vector<int> current;
            std::int64_t currentBar = 0;
            for (const auto& [bar, tick] : onsetsByBar)
            {
                if (bar != currentBar && !current.empty())
                {
                    rhythms.insert(current);
                    current.clear();
                }
                currentBar = bar;
                current.push_back(tick);
            }

            const double notes = static_cast<double>(line.notes.size());
            ++renders;
            features.onsets += report.onsetsPerBar;
            features.silence += report.silenceRatio;
            features.phrases += report.phraseCount;
            features.offGrid += notes > 0.0 ? offGrid / notes : 0.0;
            features.nonChordTones += notes > 0.0 ? outside / notes : 0.0;
            features.approaches +=
                totals.gates[static_cast<std::size_t>(arpe::testing::Gate::ApproachResolution)].whole;
            features.meanInterval += report.meanInterval;
            features.motifRecurrence += report.motifRecurrence;
            features.registerSpan += report.registerCoverage;
            features.barRhythms += static_cast<double>(rhythms.size());
        }
    for (double* value : {&features.onsets, &features.silence, &features.phrases, &features.offGrid,
                          &features.nonChordTones, &features.approaches, &features.meanInterval,
                          &features.motifRecurrence, &features.registerSpan, &features.barRhythms})
        *value /= renders;
    return features;
}
}

TEST_CASE("every improvisation control moves the feature it is named after", "[improv][controls]")
{
    const auto at = [](float ImprovSettings::*field, float value) {
        return featuresWith([field, value](ImprovSettings& settings) { settings.*field = value; });
    };

    CHECK(at(&ImprovSettings::density, 1.0f).onsets > at(&ImprovSettings::density, 0.0f).onsets * 2.0);
    CHECK(at(&ImprovSettings::rest, 0.6f).silence > at(&ImprovSettings::rest, 0.0f).silence + 0.3);
    CHECK(at(&ImprovSettings::syncopation, 1.0f).offGrid > at(&ImprovSettings::syncopation, 0.0f).offGrid + 0.08);
    CHECK(at(&ImprovSettings::tension, 1.0f).nonChordTones >
          at(&ImprovSettings::tension, 0.0f).nonChordTones + 0.02);
    CHECK(at(&ImprovSettings::chromatic, 1.0f).approaches > at(&ImprovSettings::chromatic, 0.0f).approaches);
    CHECK(at(&ImprovSettings::leaps, 1.0f).meanInterval > at(&ImprovSettings::leaps, 0.0f).meanInterval + 0.3);
    CHECK(at(&ImprovSettings::motif, 1.0f).motifRecurrence >
          at(&ImprovSettings::motif, 0.0f).motifRecurrence + 0.2);
    CHECK(at(&ImprovSettings::intensity, 1.0f).onsets > at(&ImprovSettings::intensity, 0.0f).onsets + 1.0);

    const auto shortPhrases = featuresWith([](ImprovSettings& settings) { settings.phraseBars = 1; });
    const auto longPhrases = featuresWith([](ImprovSettings& settings) { settings.phraseBars = 8; });
    CHECK(shortPhrases.phrases > longPhrases.phrases * 3.0);

    const auto direct = featuresWith([](ImprovSettings& settings) { settings.approach = false; });
    const auto approached = featuresWith([](ImprovSettings& settings) { settings.approach = true; });
    CHECK(approached.approaches > direct.approaches);

    const auto flat = featuresWith([](ImprovSettings& settings) { settings.build = false; });
    const auto building = featuresWith([](ImprovSettings& settings) { settings.build = true; });
    CHECK(building.registerSpan > flat.registerSpan + 2.0);

    const auto eighths = featuresWith([](ImprovSettings& settings) { settings.rate = arpe::GridRate::Eighth; });
    const auto sixteenths =
        featuresWith([](ImprovSettings& settings) { settings.rate = arpe::GridRate::Sixteenth; });
    CHECK(sixteenths.onsets > eighths.onsets);

    const auto plainRhythm = at(&ImprovSettings::rhythmVariety, 0.0f);
    const auto variedRhythm = at(&ImprovSettings::rhythmVariety, 1.0f);
    CHECK(plainRhythm.positions != variedRhythm.positions);

    const auto cautious = at(&ImprovSettings::creativity, 0.0f);
    const auto adventurous = at(&ImprovSettings::creativity, 1.0f);
    CHECK(cautious.pitches != adventurous.pitches);
}

TEST_CASE("strict safety is independent of creativity, chromaticism, style and phrase variation",
          "[improv][controls]")
{
    const auto corpus = arpe::testing::loadCorpus();
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (std::size_t index = 0; index < corpus.size(); index += kCorpusStride)
            for (const float extreme : {0.0f, 1.0f})
                for (const int phraseBars : {1, 8})
                {
                    const auto& entry = corpus[index];
                    auto request = arpe::testing::qualityRequest(*entry.data, static_cast<ImprovStyle>(style), kSeed,
                                                                 entry.meter);
                    auto& settings = request.settings;
                    settings.creativity = extreme;
                    settings.chromatic = extreme;
                    settings.tension = extreme;
                    settings.leaps = extreme;
                    settings.motif = 1.0f - extreme;
                    settings.rhythmVariety = extreme;
                    settings.phraseBars = phraseBars;
                    const auto totals = arpe::testing::measureLine(
                        arpe::testing::renderLine(request, kBars), request, kBars);
                    INFO("style " << style << " progression " << entry.name << " extreme " << extreme
                                  << " phrase bars " << phraseBars << ' ' << totals.trace);
                    CHECK(totals.wrongNotes == 0);
                    CHECK(totals.outOfRange == 0);
                }
}
