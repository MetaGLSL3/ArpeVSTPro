#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Core/Improv/ImprovEngine.h"
#include "Core/Improv/ImprovMetrics.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Improv/PhraseStyle.h"
#include "Core/Theory/ChordParser.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace
{
constexpr int kBars = 64;
constexpr int kSeeds = 3;

struct CorpusEntry
{
    std::string name;
    std::unique_ptr<arpe::AnalyzedProgression> data;
};

std::vector<CorpusEntry> loadCorpus()
{
    std::vector<CorpusEntry> entries;
    std::ifstream file{ARPE_IMPROV_CORPUS};
    REQUIRE(file.is_open());
    std::string line;
    while (std::getline(file, line))
    {
        const auto separator = line.find('|');
        if (separator == std::string::npos)
            continue;
        const auto parsed = arpe::ChordParser::parseProgression(line.substr(separator + 1));
        INFO("progression " << line);
        REQUIRE_FALSE(parsed.error.has_value());
        CorpusEntry entry;
        entry.name = line.substr(0, separator);
        entry.data = std::make_unique<arpe::AnalyzedProgression>();
        entry.data->progression = parsed.progression;
        entry.data->progression.revision = 1;
        entry.data->analysis = arpe::KeyAnalyzer::analyze(entry.data->progression);
        entries.push_back(std::move(entry));
    }
    return entries;
}

arpe::PhraseRequest requestFor(const arpe::AnalyzedProgression& source, arpe::ImprovStyle style, std::uint64_t seed)
{
    arpe::PhraseRequest request;
    request.source = &source;
    request.style = arpe::styleProfile(style);
    arpe::ImprovSettings settings;
    settings.style = style;
    settings.seed = seed;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    return request;
}

std::vector<arpe::MetricNote> renderNotes(const arpe::PhraseRequest& request, int bars)
{
    std::vector<arpe::MetricNote> notes;
    std::int64_t bar = 0;
    int phrase = 0;
    while (bar < bars)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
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

arpe::ImprovReport reportFor(const arpe::PhraseRequest& request)
{
    const auto notes = renderNotes(request, kBars);
    arpe::MetricWindow window;
    window.startPpq = 0.0;
    window.endPpq = request.settings.meter.barStart(kBars);
    window.low = request.settings.low;
    window.high = request.settings.high;
    window.meter = request.settings.meter;
    window.blueNotes = request.style.blueNotes;
    return arpe::ImprovMetrics::analyse(notes.data(), notes.size(), *request.source, window);
}
}

TEST_CASE("the improvisation corpus holds twelve original progressions", "[improv][corpus]")
{
    const auto corpus = loadCorpus();
    CHECK(corpus.size() == 12);
    for (const auto& entry : corpus)
        CHECK(entry.data->progression.slots.size() >= 2);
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
            for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
            {
                const auto request = requestFor(*entry.data, static_cast<arpe::ImprovStyle>(style), seed);
                REQUIRE(request.settings.approach);
                REQUIRE(request.settings.rhythmVariety >= 0.5f);
                const auto report = reportFor(request);
                INFO("style " << style << " progression " << entry.name << " seed " << seed);
                CHECK(std::abs(report.silenceRatio - static_cast<double>(request.settings.rest)) <= 0.10);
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

TEST_CASE("the real-time render equals the offline plan for every block size", "[improv][corpus]")
{
    constexpr double kSamplesPerQuarter = 24000.0;
    constexpr double kSampleRate = 48000.0;
    constexpr int kRenderBars = 64;
    constexpr int kLookaheadBars = 16;
    const auto corpus = loadCorpus();
    for (const auto& entry : corpus)
    {
        auto request = requestFor(*entry.data, arpe::ImprovStyle::Bebop, 1);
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
                               static_cast<int>(std::min<std::int64_t>(blockSize, total - start)), nullptr, 0, *events);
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

juce::String fileNameOf(const std::string& style, const std::string& progression)
{
    juce::String name = juce::String(style) + "_" + juce::String(progression);
    return name.retainCharacters("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_- ")
               .replaceCharacter(' ', '_') +
           ".mid";
}
}

TEST_CASE("render the improvisation corpus to MIDI files", "[.improvrender]")
{
    constexpr int kTicksPerQuarter = 960;
    constexpr double kMicrosecondsPerQuarter = 500000.0;
    constexpr int kChannel = 1;
    const char* configured = std::getenv("ARPE_IMPROV_RENDER_DIR");
    const juce::File folder = configured != nullptr
                                  ? juce::File(configured)
                                  : juce::File::getCurrentWorkingDirectory().getChildFile("out/improv_corpus");
    REQUIRE(folder.createDirectory());

    const auto corpus = loadCorpus();
    int written = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (const auto& entry : corpus)
        {
            const auto request = requestFor(*entry.data, static_cast<arpe::ImprovStyle>(style), 1);
            juce::MidiMessageSequence track;
            track.addEvent(juce::MidiMessage::tempoMetaEvent(static_cast<int>(kMicrosecondsPerQuarter)), 0.0);
            track.addEvent(juce::MidiMessage::textMetaEvent(3, juce::String(kStyleNames[static_cast<std::size_t>(style)]) +
                                                                   " - " + juce::String(entry.name)),
                           0.0);
            for (const auto& note : renderNotes(request, kBars))
            {
                if (note.ppq < 0.0)
                    continue;
                const double on = note.ppq * kTicksPerQuarter;
                const double off = (note.ppq + note.length) * kTicksPerQuarter;
                track.addEvent(juce::MidiMessage::noteOn(kChannel, note.pitch, static_cast<juce::uint8>(96)), on);
                track.addEvent(juce::MidiMessage::noteOff(kChannel, note.pitch), off);
            }
            track.updateMatchedPairs();
            juce::MidiFile file;
            file.setTicksPerQuarterNote(kTicksPerQuarter);
            file.addTrack(track);
            const auto target = folder.getChildFile(fileNameOf(kStyleNames[static_cast<std::size_t>(style)], entry.name));
            target.deleteFile();
            juce::FileOutputStream stream{target};
            REQUIRE(stream.openedOk());
            REQUIRE(file.writeTo(stream));
            ++written;
        }
    CHECK(written == arpe::kImprovStyleCount * static_cast<int>(corpus.size()));
}
