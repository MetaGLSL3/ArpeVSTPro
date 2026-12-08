#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <numeric>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Core/Improv/ImprovEngine.h"
#include "Core/Improv/ImprovMetrics.h"
#include "Core/Improv/NoteAudit.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Improv/PhraseStyle.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/Note.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace
{
constexpr int kBars = 64;
constexpr int kSeeds = 3;
constexpr std::size_t kMinimumCorpusProgressions = 48;
constexpr std::uint64_t kFirstSeed = 1;
constexpr int kReportSchemaVersion = 1;
constexpr int kOneBasedBarOffset = 1;
constexpr int kMidiTicksPerQuarter = 960;
constexpr int kMidiChannel = 1;
constexpr int kMidiVelocity = 96;
constexpr int kMicrosecondsPerQuarter = 500000;
constexpr std::array<const char*, arpe::kWrongNoteKinds> kWrongNoteNames{
    "outside_chord", "avoid", "across_change", "clash", "out_of_range", "chromatic"};

struct CorpusEntry
{
    std::string name;
    std::string progressionText;
    std::string key;
    std::string mode;
    std::string chordFunctions;
    std::string styleContexts;
    std::string form;
    std::vector<int> cadenceBars;
    arpe::Meter meter;
    std::unique_ptr<arpe::AnalyzedProgression> data;
};

std::vector<std::string> split(std::string_view text, char separator)
{
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const auto end = text.find(separator, start);
        fields.emplace_back(text.substr(start, end == std::string_view::npos ? text.size() - start : end - start));
        if (end == std::string_view::npos)
            break;
        start = end + 1;
    }
    return fields;
}

int parsePositiveInteger(std::string_view text)
{
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    REQUIRE(error == std::errc{});
    REQUIRE(end == text.data() + text.size());
    REQUIRE(value > 0);
    return value;
}

std::vector<int> parseCadenceBars(std::string_view text)
{
    std::vector<int> bars;
    for (const auto& field : split(text, ','))
        bars.push_back(parsePositiveInteger(field));
    return bars;
}

std::vector<CorpusEntry> loadCorpus()
{
    std::vector<CorpusEntry> entries;
    std::unordered_map<std::string, std::vector<std::string>> metadataByName;
    std::ifstream metadataFile{ARPE_IMPROV_METADATA};
    REQUIRE(metadataFile.is_open());
    std::string line;
    while (std::getline(metadataFile, line))
    {
        const auto fields = split(line, '|');
        REQUIRE(fields.size() == 8);
        REQUIRE_FALSE(fields[0].empty());
        REQUIRE_FALSE(fields[1].empty());
        REQUIRE_FALSE(fields[2].empty());
        REQUIRE_FALSE(fields[3].empty());
        REQUIRE_FALSE(fields[4].empty());
        REQUIRE_FALSE(fields[6].empty());
        const auto [iterator, inserted] = metadataByName.emplace(fields[0], fields);
        REQUIRE(inserted);
        static_cast<void>(iterator);
    }

    std::ifstream file{ARPE_IMPROV_CORPUS};
    REQUIRE(file.is_open());
    while (std::getline(file, line))
    {
        const auto separator = line.find('|');
        if (separator == std::string::npos)
            continue;
        const std::string name = line.substr(0, separator);
        const auto metadata = metadataByName.find(name);
        INFO("metadata for " << name);
        REQUIRE(metadata != metadataByName.end());
        const auto& fields = metadata->second;
        const auto meterParts = split(fields[5], '/');
        REQUIRE(meterParts.size() == 2);
        const auto meter = arpe::Meter::fromTimeSignature(parsePositiveInteger(meterParts[0]),
                                                          parsePositiveInteger(meterParts[1]));
        REQUIRE(meter.has_value());

        const std::string progressionText = line.substr(separator + 1);
        const auto parsed = arpe::ChordParser::parseProgression(progressionText);
        INFO("progression " << line);
        REQUIRE_FALSE(parsed.error.has_value());
        CorpusEntry entry;
        entry.name = name;
        entry.progressionText = progressionText;
        entry.key = fields[1];
        entry.mode = fields[2];
        entry.chordFunctions = fields[3];
        entry.styleContexts = fields[4];
        entry.form = fields[6];
        entry.cadenceBars = parseCadenceBars(fields[7]);
        entry.meter = *meter;
        entry.data = std::make_unique<arpe::AnalyzedProgression>();
        entry.data->progression = parsed.progression;
        entry.data->progression.revision = 1;
        entry.data->analysis = arpe::KeyAnalyzer::analyze(entry.data->progression);
        entries.push_back(std::move(entry));
        metadataByName.erase(metadata);
    }
    REQUIRE(metadataByName.empty());
    return entries;
}

arpe::PhraseRequest requestFor(const CorpusEntry& entry, arpe::ImprovStyle style, std::uint64_t seed)
{
    arpe::PhraseRequest request;
    request.source = entry.data.get();
    request.style = arpe::styleProfile(style);
    arpe::ImprovSettings settings;
    settings.style = style;
    settings.seed = seed;
    settings.meter = entry.meter;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    return request;
}

struct RenderTotals
{
    int notes = 0;
    int repairs = 0;
    int restsInserted = 0;
    std::array<int, arpe::kWrongNoteKinds> repairsByFailure{};
    std::array<int, arpe::kWrongNoteKinds> restsByFailure{};
};

std::vector<arpe::MetricNote> renderNotes(const arpe::PhraseRequest& request, int bars, RenderTotals* totals = nullptr)
{
    std::vector<arpe::MetricNote> notes;
    std::int64_t bar = 0;
    int phrase = 0;
    while (bar < bars)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
        if (totals != nullptr)
        {
            totals->notes += static_cast<int>(plan.notes.size());
            totals->repairs += plan.repairs;
            totals->restsInserted += plan.restsInserted;
            for (std::size_t failure = 0; failure < totals->repairsByFailure.size(); ++failure)
            {
                totals->repairsByFailure[failure] += plan.repairsByFailure[failure];
                totals->restsByFailure[failure] += plan.restsByFailure[failure];
            }
        }
        for (const auto& note : plan.notes)
        {
            arpe::MetricNote metric;
            metric.ppq = note.ppq;
            metric.length = note.length;
            metric.pitch = note.note;
            metric.phrase = phrase;
            metric.line = note.line;
            metric.finalNote = note.finalNote;
            notes.push_back(metric);
        }
        ++phrase;
        bar = slot.nextStartBar;
    }
    return notes;
}

arpe::ImprovReport metricsFor(const arpe::PhraseRequest& request, const std::vector<arpe::MetricNote>& notes)
{
    arpe::MetricWindow window;
    window.startPpq = 0.0;
    window.endPpq = request.settings.meter.barStart(kBars);
    window.low = request.settings.low;
    window.high = request.settings.high;
    window.meter = request.settings.meter;
    window.blueNotes = request.style.blueNotes;
    return arpe::ImprovMetrics::analyse(notes.data(), notes.size(), *request.source, window);
}

arpe::ImprovReport reportFor(const arpe::PhraseRequest& request)
{
    const auto notes = renderNotes(request, kBars);
    return metricsFor(request, notes);
}

int safetyViolationsFor(const arpe::PhraseRequest& request, const std::vector<arpe::MetricNote>& notes)
{
    std::vector<arpe::AuditNote> audited;
    audited.reserve(notes.size());
    for (const auto& note : notes)
        audited.push_back({note.ppq, note.length, note.pitch});
    arpe::AuditSettings settings;
    settings.style = request.style.style;
    settings.level = request.settings.safety;
    settings.low = request.settings.low;
    settings.high = request.settings.high;
    settings.meter = request.settings.meter;
    const auto report = arpe::NoteAudit::run(audited.data(), audited.size(), *request.source, nullptr, 0, settings);
    int total = 0;
    for (const int count : report.wrongNotes)
        total += count;
    return total;
}

struct ApproachCounts
{
    int total = 0;
    int resolved = 0;
};

ApproachCounts approachCountsFor(const arpe::PhraseRequest& request, const std::vector<arpe::MetricNote>& notes)
{
    std::vector<arpe::PlannedNote> planned(notes.size());
    for (std::size_t index = 0; index < notes.size(); ++index)
    {
        planned[index].ppq = notes[index].ppq;
        planned[index].length = static_cast<float>(notes[index].length);
        planned[index].note = static_cast<std::uint8_t>(notes[index].pitch);
    }

    arpe::SafetyContext context;
    context.source = request.source;
    context.safety = arpe::ImprovSafety::ResolvedChromatic;
    context.style = request.style.style;
    context.low = request.settings.low;
    context.high = request.settings.high;
    context.meter = request.settings.meter;

    ApproachCounts counts;
    for (std::size_t index = 0; index < planned.size(); ++index)
    {
        const auto masks = context.masksAt(planned[index].ppq);
        const auto pitchBit =
            static_cast<std::uint16_t>(1u << arpe::pitchClassOf(static_cast<int>(planned[index].note)));
        if ((masks.allowed & pitchBit) != 0 || (masks.chromatic & pitchBit) == 0)
            continue;
        ++counts.total;
        counts.resolved += arpe::NoteSafetyGuard::resolvesChromatic(context, planned.data(), planned.size(), index)
                               ? 1
                               : 0;
    }
    return counts;
}
}

TEST_CASE("the improvisation corpus holds at least forty-eight tagged progressions", "[improv][corpus]")
{
    const auto corpus = loadCorpus();
    CHECK(corpus.size() >= kMinimumCorpusProgressions);
    for (const auto& entry : corpus)
        CHECK(entry.data->progression.slots.size() >= 2);
}

TEST_CASE("the improvisation corpus covers chord qualities, meters, basses and scale overrides",
          "[improv][corpus]")
{
    const auto corpus = loadCorpus();
    std::array<bool, arpe::kChordQualityCount> chordQualities{};
    std::array<bool, arpe::kMeterCount> meters{};
    bool hasSlashBass = false;
    bool hasScaleOverride = false;
    bool hasSimpleMeter = false;
    bool hasCompoundMeter = false;

    for (const auto& entry : corpus)
    {
        const auto meterIndex = static_cast<std::size_t>(entry.meter.kind());
        meters[meterIndex] = true;
        hasSimpleMeter = hasSimpleMeter || entry.meter.denominator() == 4;
        hasCompoundMeter = hasCompoundMeter || entry.meter.denominator() == 8;

        double totalBeats = 0.0;
        for (const auto& slot : entry.data->progression.slots)
        {
            chordQualities[static_cast<std::size_t>(slot.chord.quality)] = true;
            hasSlashBass = hasSlashBass || slot.chord.bass != slot.chord.root;
            hasScaleOverride = hasScaleOverride || slot.scale != arpe::kAutomaticScale;
            totalBeats += slot.lengthInBeats;
        }

        const int progressionBars = static_cast<int>(std::ceil(totalBeats / entry.meter.beatsPerBar()));
        for (const int cadenceBar : entry.cadenceBars)
        {
            INFO("progression " << entry.name << " cadence bar " << cadenceBar);
            CHECK(cadenceBar <= progressionBars);
        }
    }

    CHECK(std::all_of(chordQualities.begin(), chordQualities.end(), [](bool found) { return found; }));
    CHECK(std::all_of(meters.begin(), meters.end(), [](bool found) { return found; }));
    CHECK(hasSlashBass);
    CHECK(hasScaleOverride);
    CHECK(hasSimpleMeter);
    CHECK(hasCompoundMeter);
}

TEST_CASE("every style keeps the quality thresholds over the corpus", "[improv][corpus]")
{
    const auto corpus = loadCorpus();
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        int leaps = 0;
        int recovered = 0;
        for (const auto& entry : corpus)
        {
            arpe::ImprovReport total;
            double entropy = 0.0;
            for (std::uint64_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed)
            {
                const auto request = requestFor(entry, static_cast<arpe::ImprovStyle>(style), seed);
                REQUIRE(request.settings.approach);
                REQUIRE(request.settings.rhythmVariety >= 0.5f);
                const auto report = reportFor(request);
                INFO("style " << style << " progression " << entry.name << " seed " << seed);
                CHECK(std::abs(report.interPhraseSilenceRatio -
                               static_cast<double>(request.settings.rest)) <= 0.10);
                total.strongNotes += report.strongNotes;
                total.strongChordTones += report.strongChordTones;
                total.chordChanges += report.chordChanges;
                total.changeTargets += report.changeTargets;
                total.unresolvedChromatic += report.unresolvedChromatic;
                total.outOfRange += report.outOfRange;
                entropy += report.rhythmicEntropy;
                leaps += report.leaps;
                recovered += report.recoveredLeaps;
            }
            INFO("style " << style << " progression " << entry.name);
            REQUIRE(total.strongNotes > 0);
            REQUIRE(total.chordChanges > 0);
            CHECK(static_cast<double>(total.strongChordTones) >= 0.75 * total.strongNotes);
            CHECK(static_cast<double>(total.changeTargets) >= 0.85 * total.chordChanges);
            CHECK(total.unresolvedChromatic == 0);
            CHECK(total.outOfRange == 0);
            CHECK(entropy / kSeeds >= 1.5);
        }
        INFO("style " << style << " leaps " << leaps << " recovered " << recovered);
        CHECK(static_cast<double>(recovered) >= 0.85 * leaps);
    }
}

TEST_CASE("Phase 67 safety and harmonic targets pass on the full corpus", "[improv][corpus][safety]")
{
    const auto corpus = loadCorpus();
    std::array<int, arpe::kImprovStyleCount> strongNotes{};
    std::array<int, arpe::kImprovStyleCount> stableStrongNotes{};
    std::array<int, arpe::kImprovStyleCount> chordChanges{};
    std::array<int, arpe::kImprovStyleCount> changeTargets{};
    std::array<int, arpe::kImprovStyleCount> leaps{};
    std::array<int, arpe::kImprovStyleCount> recoveredLeaps{};
    std::array<int, arpe::kImprovStyleCount> phraseEndings{};
    std::array<int, arpe::kImprovStyleCount> stablePhraseEndings{};
    std::array<RenderTotals, arpe::kImprovStyleCount> renderTotals{};
    std::array<std::string, arpe::kImprovStyleCount> unrecoveredLeapExamples{};

    for (int styleIndex = 0; styleIndex < arpe::kImprovStyleCount; ++styleIndex)
    {
        const auto style = static_cast<arpe::ImprovStyle>(styleIndex);
        for (const auto& entry : corpus)
            for (std::uint64_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed)
            {
                auto request = requestFor(entry, style, seed);
                request.settings.safety = arpe::ImprovSafety::Strict;
                RenderTotals& totals = renderTotals[static_cast<std::size_t>(styleIndex)];
                const auto notes = renderNotes(request, kBars, &totals);
                const auto report = metricsFor(request, notes);
                INFO("strict style " << styleIndex << " progression " << entry.name << " seed " << seed);
                CHECK(safetyViolationsFor(request, notes) == 0);
                CHECK(report.outOfRange == 0);
                const auto index = static_cast<std::size_t>(styleIndex);
                if (unrecoveredLeapExamples[index].empty())
                    for (std::size_t noteIndex = 1; noteIndex + 1 < notes.size(); ++noteIndex)
                    {
                        const auto& previous = notes[noteIndex - 1];
                        const auto& note = notes[noteIndex];
                        const auto& next = notes[noteIndex + 1];
                        const int leap = note.pitch - previous.pitch;
                        const int recovery = next.pitch - note.pitch;
                        if (previous.phrase == note.phrase && note.phrase == next.phrase && note.line && next.line &&
                            std::abs(leap) > arpe::ImprovMetrics::kLeapSize &&
                            !((recovery > 0) != (leap > 0) && std::abs(recovery) <= arpe::ImprovMetrics::kRecoveryStep))
                        {
                            unrecoveredLeapExamples[index] =
                                entry.name + " " + std::to_string(previous.pitch) + "->" + std::to_string(note.pitch) +
                                "->" + std::to_string(next.pitch);
                            break;
                        }
                    }
                strongNotes[index] += report.strongNotes;
                stableStrongNotes[index] += report.strongChordTones;
                chordChanges[index] += report.chordChanges;
                changeTargets[index] += report.changeTargets;
                leaps[index] += report.leaps;
                recoveredLeaps[index] += report.recoveredLeaps;
                phraseEndings[index] += report.phraseEndings;
                stablePhraseEndings[index] += report.stablePhraseEndings;
            }
    }

    int totalChordChanges = 0;
    int totalChangeTargets = 0;
    int totalNotes = 0;
    int totalRepairs = 0;
    int totalRestsInserted = 0;
    std::array<int, arpe::kWrongNoteKinds> repairTypes{};
    std::array<int, arpe::kWrongNoteKinds> restTypes{};
    for (int styleIndex = 0; styleIndex < arpe::kImprovStyleCount; ++styleIndex)
    {
        const auto index = static_cast<std::size_t>(styleIndex);
        const double stableThreshold = arpe::styleProfile(static_cast<arpe::ImprovStyle>(styleIndex)).blueNotes
                                           ? 0.75
                                           : 0.85;
        INFO("style " << styleIndex << " stable strong "
                      << stableStrongNotes[index] << "/" << strongNotes[index] << " unrecovered "
                      << unrecoveredLeapExamples[index]);
        REQUIRE(strongNotes[index] > 0);
        CHECK(static_cast<double>(stableStrongNotes[index]) >= stableThreshold * strongNotes[index]);
        const auto style = static_cast<arpe::ImprovStyle>(styleIndex);
        const double leapRecoveryThreshold =
            style == arpe::ImprovStyle::Pop ? 0.75 : style == arpe::ImprovStyle::Cinematic ? 0.80 : 0.85;
        if (leaps[index] > 0)
            CHECK(static_cast<double>(recoveredLeaps[index]) >= leapRecoveryThreshold * leaps[index]);
        REQUIRE(phraseEndings[index] > 0);
        CHECK(static_cast<double>(stablePhraseEndings[index]) >= 0.85 * phraseEndings[index]);
        totalChordChanges += chordChanges[index];
        totalChangeTargets += changeTargets[index];
        totalNotes += renderTotals[index].notes;
        totalRepairs += renderTotals[index].repairs;
        totalRestsInserted += renderTotals[index].restsInserted;
        for (std::size_t failure = 0; failure < repairTypes.size(); ++failure)
        {
            repairTypes[failure] += renderTotals[index].repairsByFailure[failure];
            restTypes[failure] += renderTotals[index].restsByFailure[failure];
        }
    }
    REQUIRE(totalChordChanges > 0);
    INFO("change targets " << totalChangeTargets << "/" << totalChordChanges);
    CHECK(static_cast<double>(totalChangeTargets) >= 0.90 * totalChordChanges);
    CHECK(totalNotes > 0);
    CHECK(static_cast<double>(totalRepairs) / totalNotes <= 0.02);
    CHECK(std::accumulate(repairTypes.begin(), repairTypes.end(), 0) == totalRepairs);
    CHECK(std::accumulate(restTypes.begin(), restTypes.end(), 0) == totalRestsInserted);

    int chromaticNotes = 0;
    int resolvedChromatic = 0;
    for (int styleIndex = 0; styleIndex < arpe::kImprovStyleCount; ++styleIndex)
        for (const auto& entry : corpus)
            for (std::uint64_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed)
            {
                auto request = requestFor(entry, static_cast<arpe::ImprovStyle>(styleIndex), seed);
                request.settings.safety = arpe::ImprovSafety::ResolvedChromatic;
                request.settings.chromatic = 1.0f;
                const auto notes = renderNotes(request, kBars);
                INFO("resolved chromatic style " << styleIndex << " progression " << entry.name << " seed " << seed);
                CHECK(safetyViolationsFor(request, notes) == 0);
                const auto approaches = approachCountsFor(request, notes);
                chromaticNotes += approaches.total;
                resolvedChromatic += approaches.resolved;
            }
    REQUIRE(chromaticNotes > 0);
    INFO("resolved approaches " << resolvedChromatic << "/" << chromaticNotes);
    CHECK(static_cast<double>(resolvedChromatic) >= 0.90 * chromaticNotes);
}

TEST_CASE("the real-time render equals the offline plan for every block size", "[improv][corpus]")
{
    constexpr double kSamplesPerQuarter = 24000.0;
    constexpr double kSampleRate = 48000.0;
    constexpr int kRenderBars = 64;
    constexpr int kLookaheadBars = 16;
    const auto corpus = loadCorpus();
    for (const auto& entry : corpus)
    {
        auto request = requestFor(entry, arpe::ImprovStyle::Bebop, kFirstSeed);
        request.settings.swing = 0.0;
        request.settings.humanize = 0.0f;
        request.settings.feelMilliseconds = 0.0f;

        std::vector<std::pair<std::int64_t, int>> offline;
        for (const auto& note : renderNotes(request, kRenderBars + kLookaheadBars))
            offline.emplace_back(std::llround(note.ppq * kSamplesPerQuarter), note.pitch);
        const auto total = static_cast<std::int64_t>(request.settings.meter.barStart(kRenderBars) * kSamplesPerQuarter);
        std::erase_if(offline, [&](const auto& note) { return note.first < 0 || note.first >= total; });

        for (const int blockSize : {32, 128, 512, 4096})
        {
            auto engine = std::make_unique<arpe::ImprovEngine>();
            engine->setProgression(*entry.data);
            arpe::StageTiming timing;
            timing.samplesPerQuarter = kSamplesPerQuarter;
            timing.sampleRate = kSampleRate;
            std::vector<std::pair<std::int64_t, int>> realtime;
            auto events = std::make_unique<arpe::StageEvents>();
            for (std::int64_t start = 0; start < total; start += blockSize)
            {
                events->clear();
                engine->render(request.settings, timing, start,
                               static_cast<int>(std::min<std::int64_t>(blockSize, total - start)), nullptr, 0,
                               nullptr, 0, *events);
                for (const auto& event : *events)
                    if (event.kind == arpe::ExpressionEventKind::NoteOn)
                        realtime.emplace_back(event.sample, event.data);
            }
            INFO("progression " << entry.name << " block " << blockSize);
            CHECK(realtime == offline);
        }
    }
}

namespace
{
const std::array<const char*, arpe::kImprovStyleCount> kStyleNames{
    "Bebop", "Ballad", "Blues", "Modal", "Latin", "Funk", "Pop", "Rock", "Ambient", "Classical", "Cinematic", "LoFi"};

juce::String fileNameOf(const std::string& style, const std::string& progression, std::uint64_t seed)
{
    juce::String name = juce::String(style) + "_" + juce::String(progression);
    if (seed != kFirstSeed)
        name += "_seed" + juce::String(std::to_string(seed));
    return name.retainCharacters("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_- ")
               .replaceCharacter(' ', '_') +
           ".mid";
}

template <typename Value, std::size_t Size>
juce::var jsonArray(const std::array<Value, Size>& values)
{
    juce::Array<juce::var> result;
    for (const auto value : values)
        result.add(juce::var(value));
    return juce::var(result);
}

template <typename Value>
juce::var jsonArray(const std::vector<Value>& values)
{
    juce::Array<juce::var> result;
    for (const auto value : values)
        result.add(juce::var(value));
    return juce::var(result);
}

juce::var jsonStringArray(std::string_view text, char separator)
{
    juce::Array<juce::var> result;
    for (const auto& value : split(text, separator))
        result.add(juce::String(value));
    return juce::var(result);
}

juce::var settingsToJson(const arpe::ImprovSettings& settings)
{
    auto* object = new juce::DynamicObject();
    object->setProperty("rate", static_cast<int>(settings.rate));
    object->setProperty("swing", static_cast<double>(settings.swing));
    object->setProperty("density", static_cast<double>(settings.density));
    object->setProperty("tension", static_cast<double>(settings.tension));
    object->setProperty("chromatic", static_cast<double>(settings.chromatic));
    object->setProperty("approach", settings.approach);
    object->setProperty("phrase_bars", settings.phraseBars);
    object->setProperty("rest", static_cast<double>(settings.rest));
    object->setProperty("low", settings.low);
    object->setProperty("high", settings.high);
    object->setProperty("seed", juce::String(std::to_string(settings.seed)));
    object->setProperty("seed_lock", settings.seedLock);
    object->setProperty("gate", static_cast<double>(settings.gate));
    object->setProperty("meter_numerator", settings.meter.numerator());
    object->setProperty("meter_denominator", settings.meter.denominator());
    object->setProperty("syncopation", static_cast<double>(settings.syncopation));
    object->setProperty("rhythm_variety", static_cast<double>(settings.rhythmVariety));
    object->setProperty("creativity", static_cast<double>(settings.creativity));
    object->setProperty("leaps", static_cast<double>(settings.leaps));
    object->setProperty("motif", static_cast<double>(settings.motif));
    object->setProperty("style", static_cast<int>(settings.style));
    object->setProperty("safety", static_cast<int>(settings.safety));
    object->setProperty("articulation", static_cast<int>(settings.articulation));
    object->setProperty("feel_milliseconds", static_cast<double>(settings.feelMilliseconds));
    object->setProperty("humanize", static_cast<double>(settings.humanize));
    object->setProperty("expression", settings.expression);
    object->setProperty("bend_range", settings.bendRange);
    object->setProperty("intensity", static_cast<double>(settings.intensity));
    object->setProperty("build", settings.build);
    object->setProperty("build_bars", settings.buildBars);
    object->setProperty("interaction", static_cast<int>(settings.interaction));
    object->setProperty("trade_bars", settings.tradeBars);
    object->setProperty("harmony", static_cast<int>(settings.harmony));
    object->setProperty("lead_channel", settings.leadChannel);
    object->setProperty("split_note", settings.splitNote);
    object->setProperty("intensity_override", static_cast<double>(settings.intensityOverride));
    return juce::var(object);
}

juce::var styleToJson(const arpe::StyleProfile& style)
{
    auto* object = new juce::DynamicObject();
    object->setProperty("style", static_cast<int>(style.style));
    object->setProperty("pickup_probability", static_cast<double>(style.pickupProbability));
    object->setProperty("contour_weights", jsonArray(style.contourWeights));
    object->setProperty("final_tone_weights", jsonArray(style.finalToneWeights));
    object->setProperty("anticipation_probability", static_cast<double>(style.anticipationProbability));
    object->setProperty("band_width_minimum", style.bandWidthMinimum);
    object->setProperty("band_width_maximum", style.bandWidthMaximum);
    object->setProperty("rhythm_allowed_mask", static_cast<int>(style.rhythm.allowedMask));
    object->setProperty("rhythm_weights", jsonArray(style.rhythm.weights));
    object->setProperty("density_scale", static_cast<double>(style.densityScale));
    object->setProperty("phrase_length_bias", style.phraseLengthBias);
    object->setProperty("scale_preference", static_cast<int>(style.scalePreference));
    object->setProperty("blue_notes", style.blueNotes);
    object->setProperty("restrict_to_key", style.restrictToKey);
    object->setProperty("hard_band", style.hardBand);
    object->setProperty("chromatic_factor", static_cast<double>(style.chromaticFactor));
    object->setProperty("device_probabilities", jsonArray(style.deviceProbability));
    object->setProperty("repeated_notes", style.repeatedNotes);
    object->setProperty("swing", static_cast<double>(style.swing));
    object->setProperty("articulation", static_cast<int>(style.articulation));
    object->setProperty("ghost_probability", static_cast<double>(style.ghostProbability));
    object->setProperty("dynamic_range", static_cast<double>(style.dynamicRange));
    object->setProperty("motif_bias", static_cast<double>(style.motifBias));
    object->setProperty("syncopation_boost", static_cast<double>(style.syncopationBoost));
    object->setProperty("fourth_reward", static_cast<double>(style.fourthReward));
    object->setProperty("octave_leaps", style.octaveLeaps);
    object->setProperty("ninth_reward", static_cast<double>(style.ninthReward));
    object->setProperty("laid_back_milliseconds", static_cast<double>(style.laidBackMilliseconds));
    return juce::var(object);
}

juce::var metadataToJson(const CorpusEntry& entry)
{
    auto* object = new juce::DynamicObject();
    object->setProperty("key_or_tonal_center", juce::String(entry.key));
    object->setProperty("mode", juce::String(entry.mode));
    object->setProperty("chord_functions", jsonStringArray(entry.chordFunctions, ';'));
    object->setProperty("style_contexts", jsonStringArray(entry.styleContexts, ';'));
    object->setProperty("meter_numerator", entry.meter.numerator());
    object->setProperty("meter_denominator", entry.meter.denominator());
    object->setProperty("form", juce::String(entry.form));
    object->setProperty("cadence_bars", jsonArray(entry.cadenceBars));
    return juce::var(object);
}

juce::var sliceToJson(const arpe::ImprovMetricSlice& slice, const CorpusEntry& entry)
{
    auto* object = new juce::DynamicObject();
    object->setProperty("phrase_index", slice.phraseIndex);
    object->setProperty("chord_index", slice.chordIndex);
    object->setProperty("chord_cycle", slice.chordCycle);
    object->setProperty("start_ppq", slice.startPpq);
    object->setProperty("end_ppq", slice.endPpq);
    object->setProperty("notes", slice.notes);
    object->setProperty("stable_notes", slice.stableNotes);
    object->setProperty("target_opportunities", slice.targetOpportunities);
    object->setProperty("target_hits", slice.targetHits);
    object->setProperty("resolved_chromatic", slice.resolvedChromatic);
    object->setProperty("unresolved_chromatic", slice.unresolvedChromatic);
    object->setProperty("phrase_endings", slice.phraseEndings);
    object->setProperty("stable_phrase_endings", slice.stablePhraseEndings);
    object->setProperty("register_low", slice.notes > 0 ? slice.registerLow : -1);
    object->setProperty("register_high", slice.notes > 0 ? slice.registerHigh : -1);
    object->setProperty("register_coverage",
                        slice.notes > 0 ? slice.registerHigh - slice.registerLow : 0);
    object->setProperty("metrical_strength_sum", slice.metricalStrengthSum);
    object->setProperty("sounding_beats", slice.soundingBeats);
    object->setProperty("stable_duration_beats", slice.stableDurationBeats);
    object->setProperty("note_density", slice.noteDensity);
    object->setProperty("silence_ratio", slice.silenceRatio);
    object->setProperty("rhythmic_entropy", slice.rhythmicEntropy);
    object->setProperty("repeated_material", slice.repeatedMaterial);
    object->setProperty("onset_role_counts", jsonArray(slice.onsetRoleCounts));
    object->setProperty("duration_role_beats", jsonArray(slice.durationRoleBeats));
    if (slice.chordIndex >= 0 &&
        slice.chordIndex < static_cast<int>(entry.data->progression.slots.size()))
    {
        const auto& chord = entry.data->progression.slots[static_cast<std::size_t>(slice.chordIndex)];
        object->setProperty("chord", juce::String(arpe::ChordParser::formatChordSlot(chord)));
    }
    return juce::var(object);
}

juce::var metricsToJson(const arpe::ImprovReport& report, const CorpusEntry& entry,
                        const arpe::PhraseRequest& request)
{
    auto* global = new juce::DynamicObject();
    global->setProperty("notes", report.notes);
    global->setProperty("window_notes", report.windowNotes);
    global->setProperty("timing_errors", report.timingErrors);
    global->setProperty("out_of_window_notes", report.outOfWindowNotes);
    global->setProperty("wrong_notes", report.wrongNotes);
    global->setProperty("strong_notes", report.strongNotes);
    global->setProperty("strong_chord_tones", report.strongChordTones);
    global->setProperty("chord_changes", report.chordChanges);
    global->setProperty("change_targets", report.changeTargets);
    global->setProperty("chromatic_notes", report.chromaticNotes);
    global->setProperty("unresolved_chromatic", report.unresolvedChromatic);
    global->setProperty("resolved_chromatic", report.resolvedChromatic);
    global->setProperty("key_drift_notes", report.keyDriftNotes);
    global->setProperty("harmonic_target_opportunities", report.harmonicTargetOpportunities);
    global->setProperty("harmonic_target_hits", report.harmonicTargetHits);
    global->setProperty("harmonic_target_misses", report.harmonicTargetMisses);
    global->setProperty("phrase_endings", report.phraseEndings);
    global->setProperty("stable_phrase_endings", report.stablePhraseEndings);
    global->setProperty("repeated_phrases", report.repeatedPhrases);
    global->setProperty("leaps", report.leaps);
    global->setProperty("recovered_leaps", report.recoveredLeaps);
    global->setProperty("out_of_range", report.outOfRange);
    global->setProperty("intervals", report.intervals);
    global->setProperty("mean_interval", report.meanInterval);
    global->setProperty("maximum_interval", report.maximumInterval);
    global->setProperty("register_coverage", report.registerCoverage);
    global->setProperty("onsets_per_bar", report.onsetsPerBar);
    global->setProperty("rhythmic_entropy", report.rhythmicEntropy);
    global->setProperty("motif_recurrence", report.motifRecurrence);
    global->setProperty("phrase_count", report.phraseCount);
    global->setProperty("mean_phrase_beats", report.meanPhraseBeats);
    global->setProperty("silence_ratio", report.silenceRatio);
    global->setProperty("inter_phrase_silence_ratio", report.interPhraseSilenceRatio);
    global->setProperty("mean_metrical_strength", report.meanMetricalStrength);
    global->setProperty("sounding_duration_beats", report.soundingDurationBeats);
    global->setProperty("stable_duration_beats", report.stableDurationBeats);
    global->setProperty("harmonic_compatibility", report.harmonicCompatibility);
    global->setProperty("onset_role_counts", jsonArray(report.onsetRoleCounts));
    global->setProperty("duration_role_beats", jsonArray(report.durationRoleBeats));
    global->setProperty("slices_truncated", report.slicesTruncated);

    juce::Array<juce::var> roleNames;
    for (std::size_t index = 0; index < arpe::kMetricNoteClassCount; ++index)
        roleNames.add(juce::String(arpe::ImprovMetrics::noteClassName(static_cast<arpe::NoteClass>(index))));
    global->setProperty("note_class_names", roleNames);

    juce::Array<juce::var> phraseReports;
    for (std::size_t index = 0; index < report.phraseReportCount; ++index)
        phraseReports.add(sliceToJson(report.phraseReports[index], entry));
    juce::Array<juce::var> chordReports;
    for (std::size_t index = 0; index < report.chordReportCount; ++index)
        chordReports.add(sliceToJson(report.chordReports[index], entry));

    auto* firstFailure = new juce::DynamicObject();
    firstFailure->setProperty("valid", report.firstFailure.valid);
    if (report.firstFailure.valid)
    {
        firstFailure->setProperty("rule", juce::String(arpe::ImprovMetrics::failureRuleName(report.firstFailure.rule)));
        firstFailure->setProperty("ppq", report.firstFailure.ppq);
        firstFailure->setProperty(
            "bar", static_cast<int>(request.settings.meter.barIndex(report.firstFailure.ppq) + kOneBasedBarOffset));
        firstFailure->setProperty("beat_in_bar", request.settings.meter.positionInBar(report.firstFailure.ppq));
        firstFailure->setProperty("phrase_index", report.firstFailure.phraseIndex);
        firstFailure->setProperty("chord_index", report.firstFailure.chordIndex);
        firstFailure->setProperty("chord_cycle", report.firstFailure.chordCycle);
        firstFailure->setProperty("pitch", report.firstFailure.pitch);
        firstFailure->setProperty("note_class",
                                  juce::String(arpe::ImprovMetrics::noteClassName(report.firstFailure.role)));
        firstFailure->setProperty("score_contribution", report.firstFailure.scoreContribution);
        if (report.firstFailure.chordIndex >= 0 &&
            report.firstFailure.chordIndex < static_cast<int>(entry.data->progression.slots.size()))
        {
            const auto& chord =
                entry.data->progression.slots[static_cast<std::size_t>(report.firstFailure.chordIndex)];
            firstFailure->setProperty("chord", juce::String(arpe::ChordParser::formatChordSlot(chord)));
        }
    }

    auto* metrics = new juce::DynamicObject();
    metrics->setProperty("global", juce::var(global));
    metrics->setProperty("per_phrase", phraseReports);
    metrics->setProperty("per_chord", chordReports);
    metrics->setProperty("first_failure", juce::var(firstFailure));
    return juce::var(metrics);
}

juce::var buildRenderReport(const CorpusEntry& entry, const arpe::PhraseRequest& request,
                            juce::MidiMessageSequence& track)
{
    auto* root = new juce::DynamicObject();
    root->setProperty("report_schema", kReportSchemaVersion);
    root->setProperty("product_version", ARPE_IMPROV_GENERATOR_VERSION);
    const char* revision = std::getenv("ARPE_IMPROV_GENERATOR_REVISION");
    const char* dirty = std::getenv("ARPE_IMPROV_GENERATOR_DIRTY");
    root->setProperty("generator_revision", juce::String(revision == nullptr ? "unknown" : revision));
    root->setProperty("generator_working_tree_dirty", dirty != nullptr && juce::String(dirty) == "true");
    root->setProperty("progression_name", juce::String(entry.name));
    root->setProperty("progression", juce::String(entry.progressionText));
    root->setProperty("style", juce::String(kStyleNames[static_cast<std::size_t>(request.settings.style)]));
    root->setProperty("seed", juce::String(std::to_string(request.settings.seed)));
    root->setProperty("render_bars", kBars);
    root->setProperty("metadata", metadataToJson(entry));
    root->setProperty("settings", settingsToJson(request.settings));
    root->setProperty("style_profile", styleToJson(request.style));
    auto* midiSettings = new juce::DynamicObject();
    midiSettings->setProperty("ticks_per_quarter", kMidiTicksPerQuarter);
    midiSettings->setProperty("channel", kMidiChannel);
    midiSettings->setProperty("velocity", kMidiVelocity);
    midiSettings->setProperty("microseconds_per_quarter", kMicrosecondsPerQuarter);
    root->setProperty("midi_settings", juce::var(midiSettings));

    juce::Array<juce::var> noteReports;
    juce::Array<juce::var> phraseReports;
    std::vector<arpe::MetricNote> metricNotes;
    std::int64_t bar = 0;
    while (bar < kBars)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
        auto* phrase = new juce::DynamicObject();
        phrase->setProperty("index", static_cast<int>(slot.index));
        phrase->setProperty("start_bar", static_cast<int>(slot.startBar + kOneBasedBarOffset));
        phrase->setProperty("next_start_bar", static_cast<int>(slot.nextStartBar + kOneBasedBarOffset));
        phrase->setProperty("length_bars", slot.lengthBars);
        phrase->setProperty("valid", plan.valid);
        phrase->setProperty("start_ppq", plan.startPpq);
        phrase->setProperty("end_ppq", plan.endPpq);
        phrase->setProperty("next_start_ppq", plan.nextStartPpq);
        phrase->setProperty("contour", static_cast<int>(plan.contour));
        phrase->setProperty("climax_index", plan.climaxIndex);
        phrase->setProperty("pickup_eighths", plan.pickupEighths);
        phrase->setProperty("repairs", plan.repairs);
        phrase->setProperty("rests_inserted", plan.restsInserted);
        phrase->setProperty("line_fallback_rests", plan.lineFallbackRests);
        auto* repairsByFailure = new juce::DynamicObject();
        auto* restsByFailure = new juce::DynamicObject();
        for (std::size_t failure = 0; failure < kWrongNoteNames.size(); ++failure)
        {
            repairsByFailure->setProperty(kWrongNoteNames[failure], plan.repairsByFailure[failure]);
            restsByFailure->setProperty(kWrongNoteNames[failure], plan.restsByFailure[failure]);
        }
        phrase->setProperty("repairs_by_failure", juce::var(repairsByFailure));
        phrase->setProperty("rests_by_failure", juce::var(restsByFailure));
        phrase->setProperty("note_count", static_cast<int>(plan.notes.size()));

        for (const auto& note : plan.notes)
        {
            arpe::MetricNote metric;
            metric.ppq = note.ppq;
            metric.length = note.length;
            metric.pitch = note.note;
            metric.phrase = static_cast<int>(slot.index);
            metric.line = note.line;
            metric.finalNote = note.finalNote;
            metricNotes.push_back(metric);

            auto* noteReport = new juce::DynamicObject();
            const auto chordSpan = arpe::ProgressionTimeline::at(request.source->progression, note.ppq);
            noteReport->setProperty("phrase_index", static_cast<int>(slot.index));
            noteReport->setProperty("ppq", note.ppq);
            noteReport->setProperty(
                "bar", static_cast<int>(request.settings.meter.barIndex(note.ppq) + kOneBasedBarOffset));
            noteReport->setProperty("beat_in_bar", request.settings.meter.positionInBar(note.ppq));
            noteReport->setProperty("pitch", static_cast<int>(note.note));
            noteReport->setProperty("length_beats", static_cast<double>(note.length));
            noteReport->setProperty("planned_velocity", static_cast<int>(note.velocity));
            noteReport->setProperty("midi_velocity", kMidiVelocity);
            noteReport->setProperty("articulation", static_cast<int>(note.articulation));
            noteReport->setProperty("motif", static_cast<int>(note.motif));
            noteReport->setProperty("structural", note.structural);
            noteReport->setProperty("ghost", note.ghost);
            noteReport->setProperty("final_note", note.finalNote);
            noteReport->setProperty("line", note.line);
            noteReport->setProperty("chord_index", chordSpan.index);
            if (chordSpan.index >= 0 &&
                chordSpan.index < static_cast<int>(request.source->progression.slots.size()))
            {
                const auto& chord = request.source->progression.slots[static_cast<std::size_t>(chordSpan.index)];
                noteReport->setProperty("chord", juce::String(arpe::ChordParser::formatChordSlot(chord)));
            }
            noteReports.add(juce::var(noteReport));

            if (note.ppq >= 0.0)
            {
                const double on = note.ppq * kMidiTicksPerQuarter;
                const double off = (note.ppq + note.length) * kMidiTicksPerQuarter;
                track.addEvent(juce::MidiMessage::noteOn(kMidiChannel, note.note,
                                                        static_cast<juce::uint8>(kMidiVelocity)),
                               on);
                track.addEvent(juce::MidiMessage::noteOff(kMidiChannel, note.note), off);
            }
        }

        phraseReports.add(juce::var(phrase));
        bar = slot.nextStartBar;
    }

    root->setProperty("notes", noteReports);
    root->setProperty("phrases", phraseReports);
    arpe::MetricWindow window;
    window.startPpq = 0.0;
    window.endPpq = request.settings.meter.barStart(kBars);
    window.low = request.settings.low;
    window.high = request.settings.high;
    window.meter = request.settings.meter;
    window.blueNotes = request.style.blueNotes;
    const auto metrics = arpe::ImprovMetrics::analyse(metricNotes.data(), metricNotes.size(), *request.source, window);
    root->setProperty("metrics", metricsToJson(metrics, entry, request));
    return juce::var(root);
}
}

TEST_CASE("improvisation render reports retain exact settings and phrase notes", "[improv][corpus]")
{
    const auto corpus = loadCorpus();
    REQUIRE_FALSE(corpus.empty());
    const auto request = requestFor(corpus.front(), arpe::ImprovStyle::Bebop, kFirstSeed);
    juce::MidiMessageSequence track;
    const auto report = buildRenderReport(corpus.front(), request, track);
    const auto parsed = juce::JSON::parse(juce::JSON::toString(report));

    REQUIRE(parsed.isObject());
    CHECK(parsed.getProperty("report_schema", 0).toString() == "1");
    CHECK(parsed.getProperty("progression_name", juce::var()).toString() == juce::String(corpus.front().name));
    CHECK(parsed.getProperty("seed", juce::var()).toString() == juce::String(std::to_string(kFirstSeed)));

    const auto settings = parsed.getProperty("settings", juce::var());
    REQUIRE(settings.isObject());
    CHECK(settings.getDynamicObject()->hasProperty("meter_numerator"));
    CHECK(settings.getDynamicObject()->hasProperty("intensity_override"));
    CHECK(settings.getDynamicObject()->getProperty("seed").toString() == juce::String(std::to_string(kFirstSeed)));

    const auto styleProfile = parsed.getProperty("style_profile", juce::var());
    REQUIRE(styleProfile.isObject());
    CHECK(styleProfile.getDynamicObject()->hasProperty("rhythm_weights"));
    CHECK(styleProfile.getDynamicObject()->hasProperty("device_probabilities"));
    const auto midiSettings = parsed.getProperty("midi_settings", juce::var());
    REQUIRE(midiSettings.isObject());
    CHECK(midiSettings.getDynamicObject()->getProperty("ticks_per_quarter").toString() ==
          juce::String(kMidiTicksPerQuarter));

    const auto notes = parsed.getProperty("notes", juce::var());
    const auto phrases = parsed.getProperty("phrases", juce::var());
    REQUIRE(notes.isArray());
    REQUIRE(phrases.isArray());
    CHECK_FALSE(notes.getArray()->isEmpty());
    CHECK_FALSE(phrases.getArray()->isEmpty());
    const auto firstPhrase = phrases.getArray()->getReference(0);
    CHECK(firstPhrase.getDynamicObject()->getProperty("line_fallback_rests").isInt());
    CHECK(firstPhrase.getDynamicObject()->getProperty("repairs_by_failure").isObject());
    CHECK(firstPhrase.getDynamicObject()->getProperty("rests_by_failure").isObject());
    CHECK(notes.getArray()->getReference(0).getDynamicObject()->hasProperty("planned_velocity"));
    CHECK(notes.getArray()->getReference(0).getDynamicObject()->getProperty("midi_velocity").toString() ==
          juce::String(kMidiVelocity));

    const auto metrics = parsed.getProperty("metrics", juce::var());
    REQUIRE(metrics.isObject());
    const auto globalMetrics = metrics.getProperty("global", juce::var());
    REQUIRE(globalMetrics.isObject());
    CHECK(globalMetrics.getDynamicObject()->hasProperty("harmonic_compatibility"));
    CHECK(globalMetrics.getDynamicObject()->hasProperty("onset_role_counts"));
    CHECK(globalMetrics.getDynamicObject()->hasProperty("inter_phrase_silence_ratio"));
    const auto phraseMetrics = metrics.getProperty("per_phrase", juce::var());
    const auto chordMetrics = metrics.getProperty("per_chord", juce::var());
    REQUIRE(phraseMetrics.isArray());
    REQUIRE(chordMetrics.isArray());
    REQUIRE_FALSE(phraseMetrics.getArray()->isEmpty());
    REQUIRE_FALSE(chordMetrics.getArray()->isEmpty());
    CHECK(phraseMetrics.getArray()->getReference(0).getDynamicObject()->hasProperty("note_density"));
    CHECK(chordMetrics.getArray()->getReference(0).getDynamicObject()->hasProperty("stable_notes"));
    CHECK(metrics.getProperty("first_failure", juce::var()).isObject());
}

TEST_CASE("render the improvisation corpus to MIDI files", "[.improvrender]")
{
    const char* configured = std::getenv("ARPE_IMPROV_RENDER_DIR");
    REQUIRE(configured != nullptr);
    const juce::File folder{configured};
    REQUIRE(folder.createDirectory());

    const auto corpus = loadCorpus();
    int written = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        for (const auto& entry : corpus)
        {
            for (std::uint64_t seed = kFirstSeed; seed < kFirstSeed + kSeeds; ++seed)
            {
                const auto request = requestFor(entry, static_cast<arpe::ImprovStyle>(style), seed);
                juce::MidiMessageSequence track;
                track.addEvent(juce::MidiMessage::tempoMetaEvent(kMicrosecondsPerQuarter), 0.0);
                track.addEvent(juce::MidiMessage::textMetaEvent(
                                   3, juce::String(kStyleNames[static_cast<std::size_t>(style)]) + " - " +
                                          juce::String(entry.name)),
                               0.0);
                const auto report = buildRenderReport(entry, request, track);
                track.updateMatchedPairs();
                juce::MidiFile file;
                file.setTicksPerQuarterNote(kMidiTicksPerQuarter);
                file.addTrack(track);
                const auto midiFileName =
                    fileNameOf(kStyleNames[static_cast<std::size_t>(style)], entry.name, seed);
                const auto target = folder.getChildFile(midiFileName);
                target.deleteFile();
                juce::FileOutputStream stream{target};
                REQUIRE(stream.openedOk());
                REQUIRE(file.writeTo(stream));
                const auto reportTarget = folder.getChildFile(midiFileName.replace(".mid", ".json"));
                reportTarget.deleteFile();
                juce::FileOutputStream reportStream{reportTarget};
                REQUIRE(reportStream.openedOk());
                REQUIRE(reportStream.writeText(juce::JSON::toString(report, true), false, false, "\n"));
                ++written;
            }
        }
    }
    CHECK(written == arpe::kImprovStyleCount * static_cast<int>(corpus.size()) * kSeeds);
}
