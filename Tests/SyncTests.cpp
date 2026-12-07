#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <vector>

#include "Core/Random.h"
#include "Core/Song/Humanizer.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SongRenderer.h"
#include "Plugin/PerformanceEngine.h"

namespace
{
using arpe::BarContext;
using arpe::ImprovStyle;
using arpe::PartId;
using arpe::SongConductor;
using arpe::SongEvent;
using arpe::SongPlan;
using arpe::SongRenderer;
using arpe::SongRenderSettings;

constexpr double kSampleRate = 44100.0;
constexpr double kSlowBpm = 90.0;
constexpr double kFastBpm = 140.0;
constexpr double kBpm = 120.0;
constexpr double kSecondsPerMinute = 60.0;
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr int kLongSongBars = 90;
constexpr int kShortSongBars = 16;
constexpr int kJumpCount = 100;
constexpr double kEpsilon = 1.0e-9;
constexpr std::array<ImprovStyle, 3> kStyles{ImprovStyle::Pop, ImprovStyle::Rock, ImprovStyle::Bebop};
constexpr std::array<std::uint32_t, 5> kSeeds{1, 7, 42, 1234, 99991};

struct Song
{
    std::unique_ptr<SongPlan> plan = std::make_unique<SongPlan>();
    std::unique_ptr<SongRenderer> renderer = std::make_unique<SongRenderer>();
    SongRenderSettings settings;
};

std::unique_ptr<Song> songOf(ImprovStyle style, std::uint32_t seed, int bars, float humanize,
                             arpe::Meter meter = arpe::Meter{})
{
    auto song = std::make_unique<Song>();
    arpe::SongInputs inputs;
    inputs.meter = meter;
    inputs.bpm = kBpm;
    inputs.settings.style = style;
    inputs.settings.seed = seed;
    inputs.settings.lengthUnit = arpe::SongLengthUnit::Bars;
    inputs.settings.barsTarget = bars;
    inputs.settings.preChorus = true;
    inputs.settings.breakdown = bars > kShortSongBars;
    arpe::SongBuilder::build(inputs, *song->plan);
    song->settings.seed = seed;
    song->settings.humanize = humanize;
    song->settings.bass.followed = style;
    song->settings.comp.followed = style;
    song->settings.drums.followed = style;
    song->settings.arp.seed = seed;
    song->settings.voicing.seed = seed;
    song->renderer->prepare(*song->plan, song->settings);
    return song;
}

double samplesPerQuarter(double bpm)
{
    return kSampleRate * kSecondsPerMinute / bpm;
}

std::vector<SongEvent> renderWhole(Song& song)
{
    std::vector<SongEvent> events;
    const double end = song.plan->meter.barStart(song.plan->totalBars);
    song.renderer->render(*song.plan, song.settings, 0.0, end,
                          [&](const SongEvent& event) { events.push_back(event); });
    return events;
}

std::vector<SongEvent> renderInBlocks(Song& song, int blockSize, double bpm)
{
    std::vector<SongEvent> events;
    const double perQuarter = samplesPerQuarter(bpm);
    const auto total =
        static_cast<std::int64_t>(std::ceil(song.plan->meter.barStart(song.plan->totalBars) * perQuarter));
    for (std::int64_t sample = 0; sample < total; sample += blockSize)
        song.renderer->render(*song.plan, song.settings, static_cast<double>(sample) / perQuarter,
                              static_cast<double>(sample + blockSize) / perQuarter,
                              [&](const SongEvent& event) { events.push_back(event); });
    return events;
}

struct TempoMap
{
    double changePpq;

    double sampleOf(double ppq) const
    {
        if (ppq <= changePpq)
            return ppq * samplesPerQuarter(kSlowBpm);
        return changePpq * samplesPerQuarter(kSlowBpm) + (ppq - changePpq) * samplesPerQuarter(kFastBpm);
    }

    double ppqOf(double sample) const
    {
        const double changeSample = changePpq * samplesPerQuarter(kSlowBpm);
        if (sample <= changeSample)
            return sample / samplesPerQuarter(kSlowBpm);
        return changePpq + (sample - changeSample) / samplesPerQuarter(kFastBpm);
    }
};

double samplePosition(const SongEvent& event, double bpm)
{
    return event.ppq * samplesPerQuarter(bpm) + event.offsetMs * kSampleRate / kMillisecondsPerSecond;
}

std::vector<int> sectionStartBars(const SongPlan& plan)
{
    std::vector<int> starts;
    for (std::size_t index = 0; index < plan.sections.size(); ++index)
        starts.push_back(plan.sectionStarts[index]);
    return starts;
}

int pitchClassOf(int pitch)
{
    return ((pitch % 12) + 12) % 12;
}
}

TEST_CASE("the conductor finds every bar in at most seven comparisons", "[song][sync]")
{
    for (const int bars : {8, 90, 400})
    {
        const auto song = songOf(ImprovStyle::Pop, 3, bars, 0.0f);
        const auto& plan = *song->plan;
        REQUIRE(plan.sectionStarts.size() == plan.sections.size() + 1);
        for (int bar = 0; bar < plan.totalBars; ++bar)
        {
            int comparisons = 0;
            const BarContext context = SongConductor::contextFor(plan, bar, comparisons);
            INFO("bar " << bar);
            CHECK(comparisons <= SongConductor::kMaximumComparisons);
            REQUIRE(context.active);
            const auto& section = plan.sections[context.sectionIndex];
            CHECK(context.sectionType == section.type);
            CHECK(plan.sectionStarts[context.sectionIndex] + context.barInSection == bar);
            CHECK(context.barsInSection == section.bars);
            const bool lastBar = context.barInSection + 1 == section.bars;
            CHECK(context.transitionOut == (lastBar ? section.transitionOut : arpe::TransitionKind::None));
            CHECK(context.hasNextSection == (context.sectionIndex + 1u < plan.sections.size()));
            CHECK(context.isFirstBarOfSong == (bar == 0));
            CHECK(context.isLastBarOfSong == (bar + 1 == plan.totalBars));
            const double barStart = plan.meter.barStart(bar);
            const double chordStart = SongConductor::chordStartBeat(plan, context.chordIndex);
            CHECK(chordStart <= barStart + kEpsilon);
            CHECK(chordStart + plan.chords[context.chordIndex].lengthInBeats > barStart + kEpsilon);
            CHECK(std::abs(chordStart + plan.chords[context.chordIndex].lengthInBeats - barStart -
                           context.beatsUntilChange) < 1.0e-6);
            for (const auto& change : context.chordChanges)
            {
                CHECK(change.beat >= 0.0);
                CHECK(change.beat < plan.meter.beatsPerBar());
                CHECK(change.chord == plan.chords[change.chordIndex].chord);
            }
        }
    }

    std::unique_ptr<SongPlan> wide = std::make_unique<SongPlan>();
    for (int index = 0; index < arpe::kMaxSongSections; ++index)
    {
        arpe::SongSection section{};
        section.bars = 2;
        wide->sections.push_back(section);
    }
    wide->totalBars = 2 * arpe::kMaxSongSections;
    arpe::SongChord chord{};
    chord.lengthInBeats = static_cast<float>(wide->totalBars * wide->meter.beatsPerBar());
    wide->chords.push_back(chord);
    SongConductor::index(*wide);
    for (int bar = 0; bar < wide->totalBars; ++bar)
    {
        int comparisons = 0;
        const auto context = SongConductor::contextFor(*wide, bar, comparisons);
        CHECK(comparisons <= SongConductor::kMaximumComparisons);
        CHECK(context.sectionIndex == bar / 2);
    }
    CHECK_FALSE(SongConductor::contextFor(*wide, wide->totalBars).active);
    CHECK_FALSE(SongConductor::neutral(5).active);
}

TEST_CASE("the attack map covers the bar at 48 ticks per quarter", "[song][sync]")
{
    CHECK(arpe::AttackMap::ticksPerBar(arpe::Meter{}) == 192);
    CHECK(arpe::AttackMap::ticksPerBar(arpe::Meter{arpe::MeterKind::TwelveEight}) == 288);
    CHECK(arpe::AttackMap::ticksPerBar(arpe::Meter{arpe::MeterKind::SevenEight}) == 168);
    arpe::AttackMap map;
    map.reset(arpe::Meter{});
    map.mark(0.0);
    map.mark(1.5);
    map.mark(3.75);
    map.mark(4.0);
    CHECK(map.has(0));
    CHECK(map.has(72));
    CHECK(map.has(180));
    CHECK_FALSE(map.has(192));
    CHECK(map.count() == 3);

    auto song = songOf(ImprovStyle::Rock, 5, kShortSongBars, 0.0f);
    SongRenderer::BarEvents events;
    song->renderer->planBar(*song->plan, song->settings, 8, events);
    CHECK(song->renderer->bassAttacks().count() > 0);
    CHECK(song->renderer->compAttacks().count() > 0);
    for (const auto& event : events)
        if (event.part == PartId::Bass)
            CHECK(
                song->renderer->bassAttacks().has(arpe::AttackMap::tickOf(event.ppq - song->plan->meter.barStart(8))));
}

TEST_CASE("choruses double the verse arpeggio rate and solos end on the next section", "[song][section]")
{
    auto song = songOf(ImprovStyle::Pop, 11, 64, 0.0f);
    song->settings.arp.rate = arpe::GridRate::Eighth;
    song->settings.arp.octaves = 1;
    song->settings.improv.style = ImprovStyle::Pop;
    song->settings.improv.safety = arpe::ImprovSafety::Strict;
    song->renderer->prepare(*song->plan, song->settings);

    int verse = -1;
    int chorus = -1;
    int solo = -1;
    int soloLast = -1;
    for (int bar = 0; bar < song->plan->totalBars; ++bar)
    {
        const BarContext context = SongConductor::contextFor(*song->plan, bar);
        if (verse < 0 && context.sectionType == arpe::SectionType::Verse)
            verse = bar;
        if (chorus < 0 && context.sectionType == arpe::SectionType::Chorus)
            chorus = bar;
        if (context.sectionType == arpe::SectionType::Solo)
        {
            solo = solo < 0 ? bar : solo;
            soloLast = bar;
        }
    }
    REQUIRE(verse >= 0);
    REQUIRE(chorus >= 0);

    arpe::SongRenderer::BarEvents verseEvents;
    arpe::SongRenderer::BarEvents chorusEvents;
    song->renderer->planBar(*song->plan, song->settings, verse, verseEvents);
    song->renderer->planBar(*song->plan, song->settings, chorus, chorusEvents);
    int verseArp = 0;
    int chorusArp = 0;
    for (const auto& event : verseEvents)
        if (event.part == PartId::Arp)
            ++verseArp;
    for (const auto& event : chorusEvents)
        if (event.part == PartId::Arp)
            ++chorusArp;
    CHECK(chorusArp == verseArp * 2);

    if (solo >= 0)
    {
        arpe::SongRenderer::BarEvents firstSolo;
        arpe::SongRenderer::BarEvents lastSolo;
        song->renderer->planBar(*song->plan, song->settings, solo, firstSolo);
        song->renderer->planBar(*song->plan, song->settings, soloLast, lastSolo);
        CHECK(std::none_of(firstSolo.begin(), firstSolo.end(), [](const SongEvent& event) {
            return event.part == PartId::Improv;
        }));
        const SongEvent* final = nullptr;
        for (const auto& event : lastSolo)
            if (event.part == PartId::Improv)
                final = &event;
        if (final != nullptr)
        {
            CHECK(final->structural);
            const BarContext context = SongConductor::contextFor(*song->plan, soloLast);
            const arpe::Chord& next = context.nextChord;
            const int root = pitchClassOf(next.root);
            const bool minorThird = next.quality == arpe::ChordQuality::Minor ||
                                    next.quality == arpe::ChordQuality::Minor7 ||
                                    next.quality == arpe::ChordQuality::MinorMajor7 ||
                                    next.quality == arpe::ChordQuality::MinorSix ||
                                    next.quality == arpe::ChordQuality::HalfDiminished ||
                                    next.quality == arpe::ChordQuality::Diminished ||
                                    next.quality == arpe::ChordQuality::Diminished7;
            const int third = pitchClassOf(next.root + (minorThird ? 3 : 4));
            const int fifth = pitchClassOf(next.root + 7);
            const int pitchClass = final->pitch % 12;
            CHECK((pitchClass == root || pitchClass == third || pitchClass == fifth));
        }
    }
}

TEST_CASE("song plan integration publishes bar context and end behaviour", "[song][integration]")
{
    auto song = songOf(ImprovStyle::Pop, 37, 32, 0.0f);
    arpe::PerformanceEngine engine;
    engine.prepare(kSampleRate);
    engine.setSongPlan(song->plan.get(), song->settings);
    CHECK(engine.songModeActive());
    const BarContext context = engine.barContext(0);
    CHECK(context.active);
    CHECK(context.sectionIndex == 0);
    arpe::ChordVoiceSnapshot snapshot;
    engine.fillSnapshot(snapshot, 0.0, 1);
    CHECK(snapshot.sectionIndex == 0);
    CHECK(snapshot.songBars == song->plan->totalBars);
    CHECK(snapshot.songBar == 0);

    const double length = song->plan->meter.barStart(song->plan->totalBars);
    song->plan->end = arpe::SongEnd::Loop;
    std::vector<SongEvent> looped;
    song->renderer->render(*song->plan, song->settings, 0.0, length * 2.0,
                           [&](const SongEvent& event) { looped.push_back(event); });
    CHECK(looped.size() > 0);

    song->plan->end = arpe::SongEnd::Stop;
    std::vector<SongEvent> stopped;
    song->renderer->render(*song->plan, song->settings, length, length + 4.0,
                           [&](const SongEvent& event) { stopped.push_back(event); });
    CHECK(stopped.empty());

    song->plan->end = arpe::SongEnd::HoldLastChord;
    std::vector<SongEvent> held;
    song->renderer->render(*song->plan, song->settings, length, length + 4.0,
                           [&](const SongEvent& event) { held.push_back(event); });
    CHECK(held.size() > 0);
    CHECK(std::none_of(held.begin(), held.end(),
                       [](const SongEvent& event) {
                           return event.part != PartId::Voices && event.part != PartId::Comp &&
                                  event.part != PartId::Bass;
                       }));
}

TEST_CASE("humanization is bounded and repeatable", "[song][sync]")
{
    for (int tick = 0; tick < 192; tick += 6)
        for (int part = 0; part < arpe::kPartCount; ++part)
        {
            const auto id = static_cast<PartId>(part);
            const double offset = arpe::Humanizer::offsetMs(9, 3, id, tick, 1.0f);
            CHECK(std::abs(offset) <= arpe::Humanizer::kMaximumHumanizeMs);
            CHECK(offset == arpe::Humanizer::offsetMs(9, 3, id, tick, 1.0f));
            CHECK(arpe::Humanizer::offsetMs(9, 3, id, tick, 0.0f) == 0.0);
        }
}

TEST_CASE("every section starts with each active part on the barline", "[song][sync]")
{
    for (const float humanize : {0.0f, 1.0f})
    {
        auto song = songOf(ImprovStyle::Pop, 11, kLongSongBars, humanize);
        const auto events = renderWhole(*song);
        const auto& plan = *song->plan;
        REQUIRE(plan.totalBars >= kLongSongBars - 2);
        for (const int startBar : sectionStartBars(plan))
        {
            const BarContext context = SongConductor::contextFor(plan, startBar);
            const double barStart = plan.meter.barStart(startBar);
            for (const auto part : {PartId::Voices, PartId::Bass, PartId::Comp, PartId::Drums, PartId::Arp})
            {
                const int entry = SongRenderer::entryBar(context, part, song->settings.matrix);
                if (entry >= context.barsInSection)
                    continue;
                const double entryStart = plan.meter.barStart(startBar + entry);
                const auto first = std::find_if(events.begin(), events.end(), [&](const SongEvent& event) {
                    return event.part == part && event.ppq >= barStart - kEpsilon;
                });
                INFO("humanize " << humanize << " bar " << startBar << " part " << static_cast<int>(part));
                REQUIRE(first != events.end());
                CHECK(first->ppq == entryStart);
                CHECK(first->humanizeExempt);
                CHECK(samplePosition(*first, kBpm) == entryStart * samplesPerQuarter(kBpm));
            }
        }
    }
}

TEST_CASE("chord changes are simultaneous on every part and humanization stays within 12 ms", "[song][sync]")
{
    auto song = songOf(ImprovStyle::Rock, 21, kLongSongBars, 1.0f);
    const auto events = renderWhole(*song);
    const auto& plan = *song->plan;

    std::set<double> changes;
    for (std::size_t index = 0; index < plan.chords.size(); ++index)
        changes.insert(SongConductor::chordStartBeat(plan, index));

    std::map<double, std::vector<const SongEvent*>> byTime;
    for (const auto& event : events)
        byTime[event.ppq].push_back(&event);

    int checkedChanges = 0;
    for (const double change : changes)
    {
        const auto found = byTime.find(change);
        if (found == byTime.end())
            continue;
        ++checkedChanges;
        std::set<PartId> parts;
        for (const auto* event : found->second)
        {
            parts.insert(event->part);
            CHECK(event->humanizeExempt);
            CHECK(samplePosition(*event, kBpm) == change * samplesPerQuarter(kBpm));
        }
        CHECK(parts.count(PartId::Voices) == 1);
    }
    CHECK(checkedChanges == static_cast<int>(changes.size()));

    int shifted = 0;
    for (const auto& [time, list] : byTime)
    {
        double low = 0.0;
        double high = 0.0;
        bool any = false;
        for (const auto* event : list)
        {
            if (event->humanizeExempt)
                continue;
            CHECK(std::abs(event->offsetMs) <= arpe::Humanizer::kMaximumHumanizeMs);
            low = any ? std::min(low, static_cast<double>(event->offsetMs)) : event->offsetMs;
            high = any ? std::max(high, static_cast<double>(event->offsetMs)) : event->offsetMs;
            any = true;
            shifted += event->offsetMs != 0.0f ? 1 : 0;
        }
        CHECK(high - low <= arpe::Humanizer::kMaximumHumanizeMs);
    }
    CHECK(shifted > 0);
}

TEST_CASE("the rendered events do not depend on the block size", "[song][sync]")
{
    for (const auto style : kStyles)
        for (const auto seed : kSeeds)
        {
            auto song = songOf(style, seed, kShortSongBars, 1.0f);
            const auto reference = renderWhole(*song);
            REQUIRE(reference.size() > 100);
            for (const int blockSize : {1, 7, 64, 512, 4096})
            {
                INFO("style " << static_cast<int>(style) << " seed " << seed << " block " << blockSize);
                CHECK(renderInBlocks(*song, blockSize, kBpm) == reference);
            }
        }
}

TEST_CASE("a jump to any bar gives the events of an uninterrupted run", "[song][sync]")
{
    auto song = songOf(ImprovStyle::Pop, 77, kLongSongBars, 1.0f);
    const auto reference = renderWhole(*song);
    const auto& plan = *song->plan;
    const double songEnd = plan.meter.barStart(plan.totalBars);
    arpe::Random random{2024};
    for (int jump = 0; jump < kJumpCount; ++jump)
    {
        const int bar = random.nextInt(plan.totalBars);
        const double from = plan.meter.barStart(bar);
        std::vector<SongEvent> jumped;
        for (double start = from; start < songEnd; start += 1.0)
            song->renderer->render(plan, song->settings, start, std::min(songEnd, start + 1.0),
                                   [&](const SongEvent& event) { jumped.push_back(event); });
        std::vector<SongEvent> expected;
        std::copy_if(reference.begin(), reference.end(), std::back_inserter(expected),
                     [&](const SongEvent& event) { return event.ppq >= from; });
        INFO("bar " << bar);
        CHECK(jumped == expected);
    }
}

TEST_CASE("a tempo change keeps section starts on barlines and anchors on the grid", "[song][sync]")
{
    auto song = songOf(ImprovStyle::Rock, 13, kLongSongBars, 1.0f);
    const auto reference = renderWhole(*song);
    const auto& plan = *song->plan;
    const TempoMap tempo{plan.meter.barStart(plan.totalBars / 2) + 1.5};
    const double songEnd = plan.meter.barStart(plan.totalBars);
    const auto totalSamples = static_cast<std::int64_t>(std::ceil(tempo.sampleOf(songEnd)));
    constexpr int kBlock = 512;

    std::vector<SongEvent> events;
    for (std::int64_t sample = 0; sample < totalSamples; sample += kBlock)
        song->renderer->render(plan, song->settings, tempo.ppqOf(static_cast<double>(sample)),
                               tempo.ppqOf(static_cast<double>(sample + kBlock)),
                               [&](const SongEvent& event) { events.push_back(event); });
    CHECK(events == reference);

    for (const int startBar : sectionStartBars(plan))
    {
        const double barStart = plan.meter.barStart(startBar);
        CHECK(std::abs(barStart - std::round(barStart / plan.meter.beatsPerBar()) * plan.meter.beatsPerBar()) <
              kEpsilon);
        for (const auto& event : events)
            if (event.ppq == barStart)
                CHECK(event.humanizeExempt);
    }
    for (const auto& event : events)
        if (event.humanizeExempt)
            CHECK(std::abs(event.ppq * arpe::AttackMap::kTicksPerQuarter -
                           std::round(event.ppq * arpe::AttackMap::kTicksPerQuarter)) < 1.0e-6);
}
