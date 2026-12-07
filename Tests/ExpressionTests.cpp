#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <vector>

#include "Core/Improv/ExpressionShaper.h"
#include "Core/Improv/ExpressionStage.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::ArticulationMode;
using arpe::ExpressionEvent;
using arpe::ExpressionEventKind;
using arpe::ExpressionShaper;
using arpe::ExpressionStage;
using arpe::ImprovStyle;
using arpe::StageTiming;

constexpr double kSampleRate = 48000.0;
constexpr double kSamplesPerQuarter = 24000.0;
constexpr std::int64_t kRenderSamples = 48000 * 40;
constexpr std::int64_t kFeelShift = 960;

std::vector<ExpressionEvent> renderEvents(const arpe::PhraseRequest& request, int blockSize,
                                          std::int64_t total = kRenderSamples)
{
    ExpressionStage stage;
    StageTiming timing;
    timing.samplesPerQuarter = kSamplesPerQuarter;
    timing.sampleRate = kSampleRate;

    std::vector<ExpressionEvent> events;
    for (std::int64_t start = 0; start < total; start += blockSize)
    {
        ExpressionStage::Events block;
        stage.render(request, timing, start, static_cast<int>(std::min<std::int64_t>(blockSize, total - start)), block);
        for (const auto& event : block)
        {
            REQUIRE(event.sample >= start);
            REQUIRE(event.sample < start + blockSize);
            events.push_back(event);
        }
    }
    return events;
}

using EventKey = std::tuple<std::int64_t, int, int, int, int>;
using TimingKey = std::tuple<int, int, std::int64_t>;

EventKey keyOf(const ExpressionEvent& event, std::int64_t shift = 0)
{
    return {event.sample + shift, static_cast<int>(event.kind), event.data, event.value, event.rank};
}

std::set<TimingKey> structuralEventKeys(const arpe::PhraseRequest& request, int bars)
{
    std::set<TimingKey> keys;
    for (const auto& plan : arpetest::planBars(request, bars))
        for (const auto& note : plan.notes)
            if (note.structural)
            {
                keys.emplace(static_cast<int>(ExpressionEventKind::NoteOn), note.note,
                             std::llround(note.ppq * kSamplesPerQuarter));
                keys.emplace(static_cast<int>(ExpressionEventKind::NoteOff), note.note,
                             std::llround((note.ppq + note.length) * kSamplesPerQuarter));
            }
    return keys;
}
}

TEST_CASE("velocity follows base, arc, accent, ghost and humanize", "[improv][expression]")
{
    arpe::VelocityInput input;
    input.humanize = 0.0;
    input.intensity = 0.0;
    CHECK(ExpressionShaper::velocity(input) == 60);
    input.intensity = 1.0;
    CHECK(ExpressionShaper::velocity(input) == 105);

    input.intensity = 0.0;
    input.arc = 1.0;
    CHECK(ExpressionShaper::velocity(input) == 75);
    input.accent = true;
    CHECK(ExpressionShaper::velocity(input) == 85);
    input.climax = true;
    CHECK(ExpressionShaper::velocity(input) == 105);

    arpe::VelocityInput ghost;
    ghost.humanize = 0.0;
    ghost.ghost = true;
    ghost.ghostDraw = 0.0f;
    CHECK(ExpressionShaper::velocity(ghost) == 35);
    ghost.ghostDraw = 1.0f;
    CHECK(ExpressionShaper::velocity(ghost) == 50);

    arpe::VelocityInput human;
    human.humanize = 1.0;
    human.variationDraw = 0.0f;
    CHECK(ExpressionShaper::velocity(human) == 75);
    human.variationDraw = 1.0f;
    CHECK(ExpressionShaper::velocity(human) == 91);

    CHECK(ExpressionShaper::humanizeMilliseconds(1.0, 0.0f) == -6.0);
    CHECK(ExpressionShaper::humanizeMilliseconds(1.0, 1.0f) == 6.0);
    CHECK(ExpressionShaper::humanizeMilliseconds(0.0, 1.0f) == 0.0);
}

TEST_CASE("articulation scales the length and legato never overlaps a repeated note", "[improv][expression]")
{
    CHECK(ExpressionShaper::length(ArticulationMode::Staccato, 1.0, 1.0, 1.0, false) == 0.35);
    CHECK(ExpressionShaper::length(ArticulationMode::Normal, 1.0, 1.0, 1.0, false) == 0.85);
    CHECK(ExpressionShaper::length(ArticulationMode::Legato, 0.5, 0.5, 0.5, false) == 0.5 + 0.25);
    CHECK(ExpressionShaper::length(ArticulationMode::Legato, 0.5, 0.5, 4.0, false) == 0.5 + 10.0 / 12.0);
    CHECK(ExpressionShaper::length(ArticulationMode::Legato, 0.5, 0.5, 4.0, true) == 0.5 * 0.85);
}

TEST_CASE("planned legato notes overlap only different pitches", "[improv][expression]")
{
    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto request = package.request(ImprovStyle::Ballad);
    request.settings.articulation = ArticulationMode::Legato;
    request.settings.density = 0.9f;
    int overlaps = 0;
    for (const auto& plan : arpetest::planBars(request, 128))
        for (std::size_t index = 0; index + 1 < plan.notes.size(); ++index)
        {
            const auto& note = plan.notes[index];
            const auto& next = plan.notes[index + 1];
            if (note.ppq + note.length > next.ppq + 1.0e-9)
            {
                ++overlaps;
                CHECK(note.note != next.note);
                CHECK(note.ppq + note.length - next.ppq <= 10.0 / 12.0 + 1.0e-6);
                if (index + 2 < plan.notes.size())
                    CHECK(note.ppq + note.length < plan.notes[index + 2].ppq);
            }
        }
    CHECK(overlaps > 0);
}

TEST_CASE("planned notes report the articulation mode used to shape them", "[improv][expression]")
{
    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto profile = package.request(ImprovStyle::Ballad);
    auto override = package.request(ImprovStyle::Funk);
    override.settings.articulation = ArticulationMode::Legato;

    for (const auto& plan : arpetest::planBars(profile, 16))
        for (const auto& note : plan.notes)
            CHECK(note.articulation == static_cast<std::uint8_t>(ArticulationMode::Legato));

    for (const auto& plan : arpetest::planBars(override, 16))
        for (const auto& note : plan.notes)
            CHECK(note.articulation == static_cast<std::uint8_t>(ArticulationMode::Legato));
}

TEST_CASE("velocities stay in range and the climax is the loudest note of its phrase", "[improv][expression]")
{
    int phrases = 0;
    int loudest = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        for (const auto& text : arpetest::corpusProgressions())
        {
            const arpetest::Package package{text};
            auto request = package.request(static_cast<ImprovStyle>(style));
            for (const auto& plan : arpetest::planBars(request, 96))
            {
                int highest = 0;
                for (const auto& note : plan.notes)
                {
                    REQUIRE(note.velocity >= 1);
                    REQUIRE(note.velocity <= 127);
                    highest = std::max<int>(highest, note.velocity);
                }
                if (plan.climaxIndex < 0)
                    continue;
                ++phrases;
                loudest += plan.notes[static_cast<std::size_t>(plan.climaxIndex)].velocity >= highest ? 1 : 0;
            }
        }
    }
    REQUIRE(phrases > 200);
    INFO(loudest << "/" << phrases);
    CHECK(static_cast<double>(loudest) >= 0.9 * phrases);
}

TEST_CASE("pitch bend values follow the bend range", "[improv][expression]")
{
    CHECK(ExpressionStage::bendValue(0.0, 2) == 8192);
    CHECK(ExpressionStage::bendValue(-1.0, 2) == 4096);
    CHECK(ExpressionStage::bendValue(-1.0, 12) == 7509);
    CHECK(ExpressionStage::bendValue(-24.0, 1) == 0);
    CHECK(ExpressionStage::bendValue(24.0, 1) == 16383);
}

TEST_CASE("no pitch bend or controller leaves the stage when expression is off", "[improv][expression]")
{
    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto request = package.request(ImprovStyle::Ballad);
    request.settings.expression = false;
    const auto events = renderEvents(request, 512);
    int notes = 0;
    for (const auto& event : events)
    {
        CHECK((event.kind == ExpressionEventKind::NoteOn || event.kind == ExpressionEventKind::NoteOff));
        notes += event.kind == ExpressionEventKind::NoteOn ? 1 : 0;
    }
    CHECK(notes > 20);
}

TEST_CASE("pitch bend is centred before every note and the vibrato depth returns to zero", "[improv][expression]")
{
    for (const auto style : {ImprovStyle::Ballad, ImprovStyle::Blues, ImprovStyle::Bebop})
    {
        const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
        auto request = package.request(style);
        request.settings.expression = true;
        request.settings.bendRange = 2;
        const auto events = renderEvents(request, 256);

        int bend = ExpressionStage::kPitchBendCentre;
        int vibrato = 0;
        int scoops = 0;
        int vibratos = 0;
        int notes = 0;
        for (const auto& event : events)
        {
            switch (event.kind)
            {
            case ExpressionEventKind::NoteOn:
                ++notes;
                REQUIRE(bend == ExpressionStage::kPitchBendCentre);
                REQUIRE(vibrato == 0);
                break;
            case ExpressionEventKind::PitchBend:
                scoops += event.value != ExpressionStage::kPitchBendCentre ? 1 : 0;
                bend = event.value;
                break;
            case ExpressionEventKind::Controller:
                REQUIRE(event.data == ExpressionStage::kVibratoController);
                vibratos += event.value > 0 ? 1 : 0;
                vibrato = event.value;
                break;
            case ExpressionEventKind::NoteOff:
                break;
            }
        }
        INFO("style " << static_cast<int>(style));
        CHECK(notes > 20);
        CHECK(scoops > 0);
        CHECK(vibratos > 0);
    }
}

TEST_CASE("legato overlaps never sound the same pitch twice", "[improv][expression]")
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    auto request = package.request(ImprovStyle::Ballad);
    request.settings.articulation = ArticulationMode::Legato;
    request.settings.density = 0.9f;
    request.settings.humanize = 0.0f;
    const auto events = renderEvents(request, 128);

    std::map<int, int> active;
    int overlapping = 0;
    int noteOns = 0;
    int heldNotes = 0;
    for (const auto& event : events)
    {
        if (event.kind == ExpressionEventKind::NoteOn)
        {
            ++noteOns;
            REQUIRE(active[event.data] == 0);
            if (heldNotes > 0)
                ++overlapping;
            ++active[event.data];
            ++heldNotes;
        }
        else if (event.kind == ExpressionEventKind::NoteOff)
        {
            --active[event.data];
            --heldNotes;
        }
    }
    CHECK(noteOns > 30);
    CHECK(overlapping > 0);
}

TEST_CASE("a feel of minus twenty milliseconds shifts every non-structural event",
          "[improv][expression]")
{
    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto neutral = package.request(ImprovStyle::Bebop);
    neutral.settings.expression = false;
    auto early = neutral;
    early.settings.feelMilliseconds = -20.0f;
    const auto structuralEvents = structuralEventKeys(neutral, 32);

    std::vector<EventKey> reference;
    for (const int blockSize : {32, 64, 512, 2048})
    {
        const auto zero = renderEvents(neutral, blockSize);
        const auto ahead = renderEvents(early, blockSize);

        std::multiset<EventKey> expected;
        for (const auto& event : zero)
            if (!structuralEvents.contains({static_cast<int>(event.kind), event.data, event.sample}) &&
                event.sample >= kFeelShift)
                expected.insert(keyOf(event, -kFeelShift));
        std::multiset<EventKey> actual;
        for (const auto& event : ahead)
            if (!structuralEvents.contains({static_cast<int>(event.kind), event.data, event.sample}) &&
                event.sample < kRenderSamples - kFeelShift)
                actual.insert(keyOf(event));

        INFO("block " << blockSize);
        REQUIRE(expected.size() > 100);
        std::multiset<EventKey> trimmed;
        for (const auto& key : expected)
            if (std::get<0>(key) < kRenderSamples - kFeelShift)
                trimmed.insert(key);
        CHECK(actual == trimmed);

        std::vector<EventKey> flat;
        for (const auto& event : zero)
            flat.push_back(keyOf(event));
        if (reference.empty())
            reference = flat;
        CHECK(flat == reference);
    }
}

TEST_CASE("a positive feel delays every non-structural event", "[improv][expression]")
{
    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto neutral = package.request();
    neutral.settings.expression = false;
    auto late = neutral;
    late.settings.feelMilliseconds = 20.0f;

    const auto zero = renderEvents(neutral, 512);
    const auto behind = renderEvents(late, 512);
    const auto structuralEvents = structuralEventKeys(neutral, 32);

    std::multiset<EventKey> expected;
    for (const auto& event : zero)
        if (!structuralEvents.contains({static_cast<int>(event.kind), event.data, event.sample}) &&
            event.sample + kFeelShift < kRenderSamples)
            expected.insert(keyOf(event, kFeelShift));
    std::multiset<EventKey> actual;
    for (const auto& event : behind)
        if (!structuralEvents.contains({static_cast<int>(event.kind), event.data, event.sample}) &&
            event.sample < kRenderSamples)
            actual.insert(keyOf(event));
    std::multiset<EventKey> trimmed;
    for (const auto& key : actual)
        if (std::get<0>(key) >= kFeelShift)
            trimmed.insert(key);
    for (const auto& key : expected)
        CHECK(trimmed.count(key) >= 1);
}

TEST_CASE("swing delays the offbeat eighth and keeps the beats", "[improv][expression]")
{
    CHECK(ExpressionStage::swungPpq(3.0, 0.6) == 3.0);
    CHECK(std::abs(ExpressionStage::swungPpq(3.5, 0.6) - 3.6) < 1.0e-12);
    CHECK(std::abs(ExpressionStage::swungPpq(3.25, 0.6) - 3.3) < 1.0e-12);
    CHECK(std::abs(ExpressionStage::swungPpq(3.75, 0.6) - 3.8) < 1.0e-12);
    CHECK(ExpressionStage::swungPpq(3.5, 0.0) == 3.5);
    CHECK(std::abs(ExpressionStage::swungPpq(0.5, 2.0) - 0.625) < 1.0e-12);

    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto straight = package.request(ImprovStyle::Bebop);
    straight.settings.humanize = 0.0f;
    straight.settings.swing = 0.0;
    auto swung = straight;
    swung.settings.swing = 0.6;

    const auto plain = renderEvents(straight, 512);
    const auto delayed = renderEvents(swung, 512);
    std::multiset<std::int64_t> expected;
    for (const auto& event : plain)
        if (event.kind == ExpressionEventKind::NoteOn)
        {
            const double ppq = static_cast<double>(event.sample) / kSamplesPerQuarter;
            expected.insert(std::llround(ExpressionStage::swungPpq(ppq, 0.6) * kSamplesPerQuarter));
        }
    std::multiset<std::int64_t> actual;
    int offbeats = 0;
    for (const auto& event : delayed)
        if (event.kind == ExpressionEventKind::NoteOn)
        {
            actual.insert(event.sample);
            offbeats += event.sample % static_cast<std::int64_t>(kSamplesPerQuarter) ==
                                static_cast<std::int64_t>(0.6 * kSamplesPerQuarter)
                            ? 1
                            : 0;
        }
    std::multiset<std::int64_t> trimmed;
    for (const auto sample : expected)
        if (sample < kRenderSamples)
            trimmed.insert(sample);
    CHECK(actual == trimmed);
    CHECK(offbeats > 20);
}

TEST_CASE("structural phrase targets stay on the grid with swing and feel enabled", "[improv][expression]")
{
    const arpetest::Package package{"Dm7 G7 Cmaj7 A7b9"};
    auto request = package.request();
    request.settings.swing = 0.8;
    request.settings.humanize = 1.0f;
    request.settings.feelMilliseconds = 15.0f;
    const auto events = renderEvents(request, 512);

    int anchors = 0;
    for (const auto& plan : arpetest::planBars(request, 32))
        for (const auto& note : plan.notes)
        {
            if (!note.structural)
                continue;
            const auto expected = std::llround(note.ppq * kSamplesPerQuarter);
            if (expected >= kRenderSamples)
                continue;
            ++anchors;
            CHECK(std::any_of(events.begin(), events.end(), [&](const ExpressionEvent& event) {
                return event.kind == ExpressionEventKind::NoteOn && event.data == note.note && event.sample == expected;
            }));
        }
    REQUIRE(anchors > 10);
}
