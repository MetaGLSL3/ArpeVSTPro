#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "AllocationGuard.h"
#include "CorpusLoader.h"
#include "QualityHarness.h"
#include "PluginRig.h"
#include "Core/Improv/ImprovEngine.h"
#include "Core/Improv/InteractionStage.h"
#include "Plugin/MidiExport.h"

namespace
{
using arpe::ImprovStyle;
using arpe::testing::CorpusEntry;

using Onsets = std::vector<std::pair<std::int64_t, int>>;

constexpr int kRuntimeBars = 16;
constexpr int kLookaheadBars = 16;
constexpr std::uint64_t kSeed = 1;
constexpr std::array<int, 6> kBlockSizes{32, 64, 256, 512, 2048, 4096};
constexpr std::array<double, 3> kSampleRates{44100.0, 48000.0, 96000.0};
constexpr std::array<double, 3> kTempos{40.0, 120.0, 240.0};
constexpr double kSecondsPerMinute = 60.0;

arpe::StageTiming timingFor(double sampleRate, double tempo)
{
    arpe::StageTiming timing;
    timing.sampleRate = sampleRate;
    timing.samplesPerQuarter = sampleRate * kSecondsPerMinute / tempo;
    return timing;
}

arpe::PhraseRequest straightRequest(const CorpusEntry& entry, ImprovStyle style)
{
    auto request = arpe::testing::qualityRequest(*entry.data, style, kSeed, entry.meter);
    request.settings.swing = 0.0;
    request.settings.humanize = 0.0f;
    request.settings.feelMilliseconds = 0.0f;
    return request;
}

Onsets offlineOnsets(const arpe::PhraseRequest& request, const arpe::StageTiming& timing, int bars)
{
    Onsets onsets;
    for (const auto& note : arpe::testing::renderLine(request, bars + kLookaheadBars).notes)
        onsets.emplace_back(arpe::InteractionStage::sampleAt(timing, note.ppq), note.pitch);
    const auto end = arpe::InteractionStage::sampleAt(timing, request.settings.meter.barStart(bars));
    std::erase_if(onsets, [end](const auto& onset) { return onset.first < 0 || onset.first >= end; });
    return onsets;
}

struct Player
{
    explicit Player(const arpe::AnalyzedProgression& source)
    {
        engine->setProgression(source);
    }

    void render(const arpe::ImprovSettings& settings, const arpe::StageTiming& timing, std::int64_t from,
                std::int64_t to, int blockSize)
    {
        for (std::int64_t start = from; start < to; start += blockSize)
        {
            events->clear();
            engine->render(settings, timing, start, static_cast<int>(std::min<std::int64_t>(blockSize, to - start)),
                           nullptr, 0, nullptr, 0, *events);
            collect();
        }
    }

    void stop(std::int64_t sample)
    {
        events->clear();
        engine->flush(sample, *events);
        collect();
    }

    void collect()
    {
        std::vector<arpe::ExpressionEvent> ordered{events->begin(), events->end()};
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto& first, const auto& second) {
            return first.sample != second.sample ? first.sample < second.sample : first.rank < second.rank;
        });
        for (const auto& event : ordered)
            if (event.kind == arpe::ExpressionEventKind::NoteOn)
            {
                onsets.emplace_back(event.sample, event.data);
                sounding[event.data] = true;
            }
            else if (event.kind == arpe::ExpressionEventKind::NoteOff)
                sounding[event.data] = false;
    }

    bool silent() const
    {
        return std::none_of(sounding.begin(), sounding.end(), [](bool held) { return held; });
    }

    std::unique_ptr<arpe::ImprovEngine> engine = std::make_unique<arpe::ImprovEngine>();
    std::unique_ptr<arpe::StageEvents> events = std::make_unique<arpe::StageEvents>();
    std::array<bool, arpe::kMidiNoteCount> sounding{};
    Onsets onsets;

    bool unrepeated() const
    {
        auto sorted = onsets;
        std::sort(sorted.begin(), sorted.end());
        return std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end();
    }
};

void checkStream(const CorpusEntry& entry, int style, double sampleRate, double tempo, int blockSize)
{
    const auto request = straightRequest(entry, static_cast<ImprovStyle>(style));
    const auto timing = timingFor(sampleRate, tempo);
    const auto total = arpe::InteractionStage::sampleAt(timing, request.settings.meter.barStart(kRuntimeBars));
    Player player{*entry.data};
    player.render(request.settings, timing, 0, total, blockSize);
    player.stop(total);
    INFO("style " << style << " progression " << entry.name << " rate " << sampleRate << " tempo " << tempo
                  << " block " << blockSize);
    CHECK(player.onsets == offlineOnsets(request, timing, kRuntimeBars));
    CHECK(player.unrepeated());
    CHECK(player.silent());
}

Onsets within(const Onsets& onsets, std::int64_t from, std::int64_t to)
{
    Onsets result;
    for (const auto& onset : onsets)
        if (onset.first >= from && onset.first < to)
            result.push_back(onset);
    return result;
}
}

TEST_CASE("the real-time stream equals the offline plan for every style and progression",
          "[improv][quality][determinism]")
{
    const auto corpus = arpe::testing::loadCorpus();
    std::size_t combination = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (const auto& entry : corpus)
        {
            const auto turn = combination++;
            checkStream(entry, style, kSampleRates[turn % kSampleRates.size()],
                        kTempos[turn / kSampleRates.size() % kTempos.size()],
                        kBlockSizes[turn % (kBlockSizes.size() - 1) + 1]);
        }
}

TEST_CASE("the real-time stream equals the offline plan for every block size, rate and tempo",
          "[improv][quality][determinism][soak]")
{
    const auto corpus = arpe::testing::loadCorpus();
    std::size_t combination = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (const auto& entry : corpus)
        {
            for (const double rate : kSampleRates)
                for (const double tempo : kTempos)
                    checkStream(entry, style, rate, tempo, kBlockSizes[combination++ % kBlockSizes.size()]);
            ++combination;
        }
}

TEST_CASE("locating and looping follow the offline timeline without stale or repeated notes",
          "[improv][quality][determinism]")
{
    constexpr int kBlock = 256;
    constexpr int kLoopStartBar = 4;
    constexpr int kLoopEndBar = 8;
    constexpr int kLocateBar = 11;
    const auto corpus = arpe::testing::loadCorpus();
    const auto timing = timingFor(kSampleRates[1], kTempos[1]);
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (const auto& entry : corpus)
        {
            const auto request = straightRequest(entry, static_cast<ImprovStyle>(style));
            const auto sampleOfBar = [&](int bar) {
                return arpe::InteractionStage::sampleAt(timing, request.settings.meter.barStart(bar));
            };
            const auto offline = offlineOnsets(request, timing, kRuntimeBars);
            const auto loop = within(offline, sampleOfBar(kLoopStartBar), sampleOfBar(kLoopEndBar));
            const auto tail = within(offline, sampleOfBar(kLocateBar), sampleOfBar(kRuntimeBars));
            INFO("style " << style << " progression " << entry.name);

            Player player{*entry.data};
            for (int pass = 0; pass < 2; ++pass)
            {
                player.onsets.clear();
                player.render(request.settings, timing, sampleOfBar(kLoopStartBar), sampleOfBar(kLoopEndBar),
                              kBlock);
                CHECK(player.onsets == loop);
            }
            player.onsets.clear();
            player.render(request.settings, timing, sampleOfBar(kLocateBar), sampleOfBar(kRuntimeBars), kBlock);
            CHECK(player.onsets == tail);
            player.stop(sampleOfBar(kRuntimeBars));
            CHECK(player.silent());
        }
}

TEST_CASE("state changes during playback never leave or repeat a note", "[improv][quality][determinism]")
{
    constexpr int kBlock = 512;
    constexpr int kChangeBlocks = 61;
    constexpr int kChanges = 240;
    const auto corpus = arpe::testing::loadCorpus();
    const auto timing = timingFor(kSampleRates[1], kTempos[1]);
    Player player{*corpus.front().data};
    std::int64_t position = 0;
    for (int change = 0; change < kChanges; ++change)
    {
        const auto& entry = corpus[static_cast<std::size_t>(change) % corpus.size()];
        auto request = straightRequest(entry, static_cast<ImprovStyle>(change % arpe::kImprovStyleCount));
        request.settings.seed = static_cast<std::uint64_t>(change) + 1;
        request.settings.interaction = static_cast<arpe::InteractionMode>(change % arpe::kInteractionModeCount);
        auto source = *entry.data;
        source.progression.revision = static_cast<std::uint32_t>(change) + 2;
        player.engine->setProgression(source);
        const auto end = position + static_cast<std::int64_t>(kChangeBlocks) * kBlock;
        player.render(request.settings, timing, position, end, kBlock);
        position = end;
    }
    player.stop(position);
    CHECK_FALSE(player.onsets.empty());
    CHECK(player.unrepeated());
    CHECK(player.silent());
}

TEST_CASE("long runs, response modes and plan invalidation never allocate", "[improv][quality][realtime]")
{
    constexpr int kBlock = 512;
    constexpr int kBlocksPerSection = 400;
    constexpr int kLeadPeriod = 20;
    constexpr int kLeadHold = 8;
    const auto corpus = arpe::testing::loadCorpus();
    const auto timing = timingFor(kSampleRates[1], kTempos[1]);
    auto engine = std::make_unique<arpe::ImprovEngine>();
    auto events = std::make_unique<arpe::StageEvents>();
    engine->setProgression(*corpus.front().data);
    std::int64_t position = 0;
    std::size_t emitted = 0;

    arpe::testing::AllocationGuard guard;
    arpe::testing::AllocationGuard::resetCount();
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int mode = 0; mode < arpe::kInteractionModeCount; ++mode)
        {
            const auto& entry = corpus[static_cast<std::size_t>(style * arpe::kInteractionModeCount + mode) %
                                       corpus.size()];
            auto settings = straightRequest(entry, static_cast<ImprovStyle>(style)).settings;
            settings.interaction = static_cast<arpe::InteractionMode>(mode);
            engine->setProgression(*entry.data);
            for (int block = 0; block < kBlocksPerSection; ++block, position += kBlock)
            {
                const int phase = block % kLeadPeriod;
                const arpe::LeadEvent lead{position, static_cast<std::uint8_t>(60 + block % 12), 100, phase == 0};
                const int leadCount = phase == 0 || phase == kLeadHold ? 1 : 0;
                events->clear();
                engine->render(settings, timing, position, kBlock, &lead, leadCount, nullptr, 0, *events);
                emitted += events->size();
            }
        }
    CHECK(arpe::testing::AllocationGuard::allocations() == 0);
    CHECK(emitted > 0);
}

TEST_CASE("the worst case phrase is planned within the phrase budget", "[improv][quality][benchmark]")
{
    constexpr double kBudgetMicroseconds = 200.0;
    constexpr int kPhraseBars = 8;
    constexpr int kRuns = 200;
    auto data = std::make_unique<arpe::AnalyzedProgression>();
    for (int chord = 0; chord < arpe::kMaxChords; ++chord)
    {
        arpe::ChordSlot slot{};
        slot.chord.root = static_cast<std::uint8_t>(chord * 7 % arpe::testing::kPitchClasses);
        slot.chord.bass = slot.chord.root;
        slot.chord.quality = static_cast<arpe::ChordQuality>(chord % arpe::kChordQualityCount);
        slot.lengthInBeats = 0.5f;
        data->progression.slots.push_back(slot);
    }
    data->progression.revision = 1;
    data->analysis = arpe::KeyAnalyzer::analyze(data->progression);

    std::array<arpe::SoundingNote, 64> band{};
    for (std::size_t index = 0; index < band.size(); ++index)
        band[index] = {static_cast<double>(index) * 0.5, 1.0,
                       static_cast<std::uint8_t>(36 + index % 36), arpe::PartId::Comp};

    auto plan = std::make_unique<arpe::PhrasePlan>();
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        auto request =
            arpe::testing::qualityRequest(*data, static_cast<ImprovStyle>(style), kSeed, arpe::Meter{});
        request.settings.phraseBars = kPhraseBars;
        request.settings.density = 1.0f;
        request.settings.rest = 0.0f;
        request.settings.motif = 1.0f;
        request.settings.chromatic = 1.0f;
        request.soundingNotes = band.data();
        request.soundingCount = band.size();
        request.arcPlanning = true;

        auto slot = arpe::PhrasePlanner::slotAt(request.settings, 0);
        for (std::int64_t bar = 0; bar < arpe::PhrasePlanner::kFrameBars && slot.lengthBars < kPhraseBars;)
        {
            slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
            bar = slot.nextStartBar;
        }

        double best = 1.0e9;
        for (int run = 0; run < kRuns; ++run)
        {
            const auto begin = std::chrono::steady_clock::now();
            arpe::PhrasePlanner::plan(request, slot, *plan);
            const auto finish = std::chrono::steady_clock::now();
            best = std::min(best, std::chrono::duration<double, std::micro>(finish - begin).count());
        }
        INFO("style " << style << " bars " << slot.lengthBars << " best " << best << " us");
        CHECK(plan->valid);
#ifdef NDEBUG
        CHECK(best < kBudgetMicroseconds);
#endif
    }
}

TEST_CASE("the MIDI export of every style equals the real-time output", "[midi][export][quality]")
{
    constexpr int kRealTimeBlock = 128;
    constexpr double kRate = 48000.0;
    constexpr double kSamplesPerQuarter = 24000.0;
    constexpr double kTailSeconds = 0.1;
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;

    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        arpetest::PluginRig rig{kRealTimeBlock, kRate};
        rig.set(arpe::ParameterIds::hostSync, 0.0f);
        rig.set(arpe::ParameterIds::synthOn, 0.0f);
        rig.onlyPart(arpe::ParameterIds::improvOn);
        rig.set(arpe::ParameterIds::improvStyle, static_cast<float>(style));

        juce::MemoryBlock state;
        rig.processor->getStateInformation(state);
        const auto score = arpe::MidiExport::render(state, 2);
        const auto file = arpe::MidiFileExporter::build(score);
        const auto ticks = arpe::MidiFileExporter::kTicksPerQuarter;
        const auto endTick = static_cast<std::int64_t>(score.endPpq * ticks);
        rig.runSeconds(score.endPpq * kSamplesPerQuarter / kRate + kTailSeconds);

        Onsets exported;
        for (int track = 1; track < file.getNumTracks(); ++track)
            for (const auto* holder : *file.getTrack(track))
            {
                const auto tick = std::llround(holder->message.getTimeStamp());
                if (holder->message.isNoteOn() && tick < endTick)
                    exported.emplace_back(tick, holder->message.getNoteNumber());
            }
        Onsets played;
        for (const auto& event : rig.events)
        {
            const auto tick = std::llround(static_cast<double>(event.sample) / kSamplesPerQuarter * ticks);
            if (event.isNoteOn && tick < endTick)
                played.emplace_back(tick, event.note);
        }
        std::sort(exported.begin(), exported.end());
        std::sort(played.begin(), played.end());
        INFO("style " << style << " exported " << exported.size() << " played " << played.size());
        REQUIRE_FALSE(exported.empty());
        REQUIRE(exported.size() == played.size());
        for (std::size_t index = 0; index < exported.size(); ++index)
        {
            CHECK(std::abs(exported[index].first - played[index].first) <= 1);
            CHECK(exported[index].second == played[index].second);
        }
    }
}
