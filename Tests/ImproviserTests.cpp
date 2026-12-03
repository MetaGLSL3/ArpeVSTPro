#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string_view>
#include <vector>

#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Performance/Improviser.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/Note.h"

namespace
{
struct PlayedNote
{
    double ppq;
    int note;
    int velocity;
    arpe::ImprovContext context;
};

class ProgressionContext
{
public:
    explicit ProgressionContext(std::string_view text)
    {
        const auto parsed = arpe::ChordParser::parseProgression(text);
        REQUIRE_FALSE(parsed.error.has_value());
        progression = parsed.progression;
        player->setProgression(progression);
        for (const auto& slot : progression.slots)
            loopLength += slot.lengthInBeats;
    }

    arpe::ImprovContext operator()(double ppq) const
    {
        const auto position = player->locate(ppq);
        const auto count = progression.slots.size();
        const auto index = static_cast<std::size_t>(position.chordIndex);
        const auto& slot = progression.slots[index];
        return {slot.chord, progression.slots[(index + 1) % count].chord,
                position.chordStart + slot.lengthInBeats, position.cycle,
                static_cast<double>(position.cycle) * loopLength};
    }

    double loopLength = 0.0;

private:
    arpe::Progression progression{};
    std::unique_ptr<arpe::ProgressionPlayer> player = std::make_unique<arpe::ProgressionPlayer>();
};

std::vector<PlayedNote> improvise(const arpe::ImprovSettings& settings, const ProgressionContext& context,
                                  double from, double to, double blockBeats = 0.37)
{
    arpe::Improviser improviser;
    std::vector<PlayedNote> played;

    for (double start = from; start < to; start += blockBeats)
    {
        const double end = std::min(start + blockBeats, to);
        improviser.generate(settings, start, end, context, [&](const arpe::NoteEvent& event) {
            played.push_back({event.ppq, event.note, event.velocity, context(event.ppq)});
        });
    }
    return played;
}

bool inMask(unsigned mask, int note)
{
    return (mask >> arpe::pitchClassOf(note) & 1u) != 0;
}

bool isApproachNote(const PlayedNote& played)
{
    const int third = arpe::Improviser::thirdOf(played.context.next);
    const int distance = arpe::pitchClassOf(played.note - third);
    return distance == 1 || distance == 11;
}

bool sameChordSpan(const PlayedNote& a, const PlayedNote& b)
{
    return a.context.cycle == b.context.cycle && a.context.chordEnd == b.context.chordEnd;
}
}

TEST_CASE("metric weights and phrase rests", "[improv]")
{
    CHECK(arpe::Improviser::metricWeight(0.0) == 1.0);
    CHECK(arpe::Improviser::metricWeight(8.0) == 1.0);
    CHECK(arpe::Improviser::metricWeight(3.0) == 0.9);
    CHECK(arpe::Improviser::metricWeight(2.5) == 0.7);
    CHECK(arpe::Improviser::metricWeight(2.25) == 0.5);
    CHECK(arpe::Improviser::metricWeight(-4.0) == 1.0);
    CHECK(arpe::Improviser::isStrong(1.0));
    CHECK_FALSE(arpe::Improviser::isStrong(1.5));

    arpe::ImprovSettings settings;
    settings.phraseBars = 2;
    settings.rest = 0.25f;
    CHECK_FALSE(arpe::Improviser::isResting(settings, 5.75));
    CHECK(arpe::Improviser::isResting(settings, 6.0));
    CHECK(arpe::Improviser::isResting(settings, 7.9));
    CHECK_FALSE(arpe::Improviser::isResting(settings, 8.0));
    settings.rest = 0.0f;
    CHECK_FALSE(arpe::Improviser::isResting(settings, 7.9));
}

TEST_CASE("note weights follow the table", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.tension = 0.5f;
    settings.chromatic = 0.8f;
    const auto chord = arpe::ChordParser::parseChordSlot("C")->chord;
    const arpe::MelodicMemory none{};
    const auto weight = [&](int note, bool strong) {
        return arpe::Improviser::noteWeight(settings, chord, note, strong, none);
    };

    CHECK(weight(60, true) == 1.0);
    CHECK(weight(60, false) == 0.5);
    CHECK(weight(62, true) == 0.35 * 0.5);
    CHECK(weight(62, false) == 0.4 * 0.5);
    CHECK(weight(71, true) == 0.15);
    CHECK(weight(71, false) == 0.6);
    CHECK(weight(65, true) == 0.15 * 0.05);
    CHECK(weight(65, false) == 0.6 * 0.5);
    CHECK(weight(61, true) == 0.0);
    CHECK(std::abs(weight(61, false) - 0.25 * 0.8) < 1e-6);
}

TEST_CASE("melodic memory shapes the weights", "[improv]")
{
    arpe::ImprovSettings settings;
    const auto chord = arpe::ChordParser::parseChordSlot("C")->chord;
    const arpe::MelodicMemory afterLeap{60, 7, true, true};
    const arpe::MelodicMemory afterStep{60, 2, true, true};
    const auto weight = [&](int note, const arpe::MelodicMemory& memory) {
        return arpe::Improviser::noteWeight(settings, chord, note, true, memory);
    };
    const auto base = [&](int note) { return arpe::Improviser::noteWeight(settings, chord, note, true, {}); };
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-12; };

    CHECK(near(weight(60, afterStep), base(60) * 0.3));
    CHECK(near(weight(64, afterStep), base(64) * std::exp(-1.0) * 1.4));
    CHECK(near(weight(55, afterStep), base(55) * std::exp(-5.0 / 4.0)));
    CHECK(near(weight(59, afterLeap), base(59) * std::exp(-1.0 / 4.0) * 1.8));
    CHECK(near(weight(55, afterLeap), base(55) * std::exp(-5.0 / 4.0)));
}

TEST_CASE("density zero plays nothing", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.density = 0.0f;
    const ProgressionContext context{"Dm7 G7 Cmaj7 A7b9"};
    CHECK(improvise(settings, context, 0.0, 64.0).empty());
}

TEST_CASE("full density without rest fills every downbeat", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.density = 1.0f;
    settings.rest = 0.0f;
    const ProgressionContext context{"Dm7 G7 Cmaj7 A7b9"};
    const auto played = improvise(settings, context, 0.0, 64.0);

    std::set<double> times;
    for (const auto& note : played)
        times.insert(note.ppq);

    for (double downbeat = 0.0; downbeat < 64.0; downbeat += 4.0)
    {
        INFO("downbeat " << downbeat);
        CHECK(times.count(downbeat) == 1);
    }
}

TEST_CASE("without chromaticism every note belongs to the active scale", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.chromatic = 0.0f;
    settings.density = 0.8f;
    const ProgressionContext context{"Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8"};

    for (const bool approach : {false, true})
    {
        settings.approach = approach;
        const auto played = improvise(settings, context, 0.0, 128.0);
        REQUIRE(played.size() > 100);

        int outside = 0;
        for (std::size_t index = 0; index < played.size(); ++index)
        {
            const auto& note = played[index];
            if (inMask(arpe::scaleMask(note.context.current), note.note))
                continue;

            const bool lastOfChord = index + 1 == played.size() || !sameChordSpan(note, played[index + 1]);
            const bool allowedApproach = approach && lastOfChord && isApproachNote(note);
            outside += allowedApproach ? 0 : 1;
        }

        INFO("approach " << approach);
        CHECK(outside == 0);
    }
}

TEST_CASE("chromatic notes resolve by semitone", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.chromatic = 1.0f;
    settings.density = 0.9f;
    settings.approach = false;
    const ProgressionContext context{"Dm7 G7 Cmaj7 A7b9"};
    const auto played = improvise(settings, context, 0.0, 256.0);

    int chromaticNotes = 0;
    int unresolved = 0;
    for (std::size_t index = 0; index + 1 < played.size(); ++index)
    {
        const auto& note = played[index];
        const auto& next = played[index + 1];
        if (inMask(arpe::scaleMask(note.context.current), note.note) || !sameChordSpan(note, next))
            continue;

        ++chromaticNotes;
        const unsigned resolving = arpe::scaleMask(next.context.current) | arpe::pitchClassMask(next.context.current);
        const bool resolves = std::abs(next.note - note.note) == 1 && inMask(resolving, next.note);
        unresolved += resolves ? 0 : 1;
    }

    CHECK(chromaticNotes > 20);
    CHECK(unresolved == 0);
}

TEST_CASE("chord changes are approached and land on the new third", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.density = 0.7f;
    settings.approach = true;
    const ProgressionContext context{"Dm7 G7 Cmaj7 A7b9"};
    const auto played = improvise(settings, context, 0.0, 256.0);

    int changes = 0;
    int missedApproaches = 0;
    int missedThirds = 0;
    for (std::size_t index = 0; index + 1 < played.size(); ++index)
    {
        const auto& before = played[index];
        const auto& after = played[index + 1];
        if (sameChordSpan(before, after))
            continue;

        ++changes;
        missedApproaches += isApproachNote(before) ? 0 : 1;

        const bool sameCycle = before.context.cycle == after.context.cycle;
        const bool afterIsAlsoLast =
            index + 2 >= played.size() || !sameChordSpan(after, played[index + 2]);
        if (sameCycle && !afterIsAlsoLast)
            missedThirds += arpe::pitchClassOf(after.note) == arpe::Improviser::thirdOf(after.context.current) ? 0 : 1;
    }

    CHECK(changes > 30);
    CHECK(missedApproaches == 0);
    CHECK(missedThirds == 0);
}

TEST_CASE("a locked seed replays identical cycles", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.density = 0.6f;
    const ProgressionContext context{"Dm7 G7 Cmaj7 A7b9"};

    const auto cyclesOf = [&](bool locked) {
        settings.seedLock = locked;
        const auto played = improvise(settings, context, 0.0, 4 * context.loopLength);
        std::vector<std::vector<std::pair<double, int>>> cycles(4);
        for (const auto& note : played)
        {
            const auto cycle = static_cast<std::size_t>(note.context.cycle);
            cycles[cycle].push_back({note.ppq - static_cast<double>(cycle) * context.loopLength, note.note});
        }
        return cycles;
    };

    const auto locked = cyclesOf(true);
    REQUIRE_FALSE(locked[0].empty());
    CHECK(locked[1] == locked[0]);
    CHECK(locked[2] == locked[0]);
    CHECK(locked[3] == locked[0]);

    const auto unlocked = cyclesOf(false);
    CHECK(unlocked[1] != unlocked[0]);
}

TEST_CASE("chord tones dominate strong slots", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.rate = arpe::GridRate::Quarter;
    settings.density = 1.0f;
    settings.rest = 0.0f;
    settings.approach = false;
    const ProgressionContext context{"Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8"};
    const auto played = improvise(settings, context, 0.0, 12500.0, 1.0);

    REQUIRE(played.size() >= 10000);
    int chordTones = 0;
    for (std::size_t index = 0; index < 10000; ++index)
    {
        const auto& note = played[index];
        REQUIRE(arpe::Improviser::isStrong(note.ppq));
        chordTones += inMask(arpe::pitchClassMask(note.context.current), note.note) ? 1 : 0;
    }

    INFO("chord tones " << chordTones);
    CHECK(chordTones >= 6000);
}

TEST_CASE("velocity follows the metric weight within eight steps", "[improv]")
{
    arpe::ImprovSettings settings;
    settings.density = 1.0f;
    settings.rest = 0.0f;
    const ProgressionContext context{"C"};
    const auto played = improvise(settings, context, 0.0, 64.0);

    int outside = 0;
    for (const auto& note : played)
    {
        const double expected = 40.0 + 80.0 * arpe::Improviser::metricWeight(note.ppq);
        outside += std::abs(note.velocity - expected) <= 8.0 ? 0 : 1;
    }
    CHECK(outside == 0);
}
