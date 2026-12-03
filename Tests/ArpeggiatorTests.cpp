#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <set>
#include <string_view>
#include <vector>

#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Performance/Arpeggiator.h"
#include "Core/Theory/ChordParser.h"

namespace
{
arpe::VoiceNotes voicesOf(std::initializer_list<int> notes)
{
    arpe::VoiceNotes voices;
    for (const int note : notes)
        voices.push_back(note);
    return voices;
}

std::vector<int> sequence(arpe::ArpMode mode, std::initializer_list<int> notes, int steps, int octaves = 1,
                          std::uint64_t seed = 1)
{
    const auto pool = arpe::Arpeggiator::buildPool(voicesOf(notes), mode, octaves);
    std::vector<int> played;
    for (int step = 0; step < steps; ++step)
        played.push_back(arpe::Arpeggiator::noteAt(mode, pool, step, seed));
    return played;
}

struct PlayedNote
{
    double ppq;
    int note;
    int velocity;
    float length;

    friend bool operator==(const PlayedNote&, const PlayedNote&) = default;
};

std::vector<PlayedNote> generate(const arpe::ArpSettings& settings, double from, double to,
                                 std::initializer_list<int> notes)
{
    const auto voices = voicesOf(notes);
    std::vector<PlayedNote> played;
    arpe::Arpeggiator::generate(
        settings, from, to, [&voices](double) { return voices; },
        [&played](const arpe::NoteEvent& event) {
            played.push_back({event.ppq, event.note, event.velocity, event.lengthBeats});
        });
    return played;
}
}

TEST_CASE("arpeggiator modes play the documented sequences", "[arp]")
{
    using arpe::ArpMode;
    const auto chord = {60, 64, 67, 71};

    CHECK(sequence(ArpMode::Up, chord, 4) == std::vector<int>{60, 64, 67, 71});
    CHECK(sequence(ArpMode::Down, chord, 4) == std::vector<int>{71, 67, 64, 60});
    CHECK(sequence(ArpMode::UpDown, chord, 7) == std::vector<int>{60, 64, 67, 71, 67, 64, 60});
    CHECK(sequence(ArpMode::DownUp, chord, 7) == std::vector<int>{71, 67, 64, 60, 64, 67, 71});
    CHECK(sequence(ArpMode::Converge, chord, 4) == std::vector<int>{60, 71, 64, 67});
    CHECK(sequence(ArpMode::Diverge, chord, 4) == std::vector<int>{67, 64, 71, 60});
    CHECK(sequence(ArpMode::Pedal, chord, 7) == std::vector<int>{60, 64, 60, 67, 60, 71, 60});
    CHECK(sequence(ArpMode::VoicePath, chord, 5) == std::vector<int>{60, 64, 67, 71, 60});
    CHECK(sequence(ArpMode::AsPlayed, {64, 60, 71, 67}, 4) == std::vector<int>{64, 60, 71, 67});
    CHECK(sequence(ArpMode::Up, {64, 60, 71, 67}, 4) == std::vector<int>{60, 64, 67, 71});
}

TEST_CASE("random mode stays in the pool and repeats with its seed", "[arp]")
{
    const auto first = sequence(arpe::ArpMode::Random, {60, 64, 67, 71}, 400, 1, 5);
    const auto again = sequence(arpe::ArpMode::Random, {60, 64, 67, 71}, 400, 1, 5);
    const auto other = sequence(arpe::ArpMode::Random, {60, 64, 67, 71}, 400, 1, 6);

    CHECK(first == again);
    CHECK(first != other);
    CHECK(std::set<int>(first.begin(), first.end()) == std::set<int>{60, 64, 67, 71});
}

TEST_CASE("odd pools and tiny pools", "[arp]")
{
    using arpe::ArpMode;
    CHECK(sequence(ArpMode::Converge, {60, 64, 67}, 3) == std::vector<int>{60, 67, 64});
    CHECK(sequence(ArpMode::UpDown, {60, 64}, 4) == std::vector<int>{60, 64, 60, 64});
    CHECK(sequence(ArpMode::UpDown, {60}, 2) == std::vector<int>{60, 60});
    CHECK(sequence(ArpMode::Pedal, {60}, 2) == std::vector<int>{60, 60});
    CHECK(arpe::Arpeggiator::noteAt(ArpMode::Up, {}, 0, 1) == -1);
}

TEST_CASE("pool spans octaves, drops notes above 127 and holds 32 notes", "[arp]")
{
    CHECK(sequence(arpe::ArpMode::Up, {60, 64, 67, 71}, 8, 2) ==
          std::vector<int>{60, 64, 67, 71, 72, 76, 79, 83});

    const auto high = arpe::Arpeggiator::buildPool(voicesOf({100, 110, 120}), arpe::ArpMode::Up, 4);
    CHECK(std::vector<int>(high.begin(), high.end()) == std::vector<int>{100, 110, 112, 120, 122, 124});

    const auto wide = arpe::Arpeggiator::buildPool(voicesOf({48, 55, 64, 72}), arpe::ArpMode::Up, 2);
    CHECK(std::vector<int>(wide.begin(), wide.end()) == std::vector<int>{48, 55, 60, 64, 67, 72, 76, 84});

    const auto full =
        arpe::Arpeggiator::buildPool(voicesOf({36, 40, 43, 47, 50, 53, 57, 60}), arpe::ArpMode::Up, 4);
    CHECK(full.size() == static_cast<std::size_t>(arpe::kMaxArpPool));
    CHECK(full[31] == 96);

    CHECK(arpe::Arpeggiator::buildPool(voicesOf({60, 64}), arpe::ArpMode::Up, 9).size() == 8);
    CHECK(arpe::Arpeggiator::buildPool(voicesOf({60, 64}), arpe::ArpMode::VoicePath, 3).size() == 2);
}

TEST_CASE("gate and ratchet shape each step", "[arp]")
{
    arpe::ArpSettings settings;
    settings.rate = arpe::GridRate::Eighth;
    settings.gate = 0.5f;
    settings.ratchet = 2;
    settings.velocity = arpe::VelocityPattern::Flat;

    const auto played = generate(settings, 0.0, 1.0, {60, 64});
    REQUIRE(played.size() == 4);
    CHECK(played[0] == PlayedNote{0.0, 60, 100, 0.125f});
    CHECK(played[1] == PlayedNote{0.25, 60, 100, 0.125f});
    CHECK(played[2] == PlayedNote{0.5, 64, 100, 0.125f});
    CHECK(played[3] == PlayedNote{0.75, 64, 100, 0.125f});

    settings.ratchet = 1;
    settings.gate = 0.01f;
    CHECK(std::abs(generate(settings, 0.0, 0.5, {60})[0].length - 0.025f) < 1e-6f);
    settings.gate = 2.0f;
    CHECK(generate(settings, 0.0, 0.5, {60})[0].length == 0.5f);
}

TEST_CASE("ratchet repeats land in the block that contains them", "[arp]")
{
    arpe::ArpSettings settings;
    settings.rate = arpe::GridRate::Quarter;
    settings.ratchet = 4;

    const auto whole = generate(settings, 0.0, 2.0, {60, 64});
    auto split = generate(settings, 0.0, 0.6, {60, 64});
    const auto rest = generate(settings, 0.6, 2.0, {60, 64});
    split.insert(split.end(), rest.begin(), rest.end());

    CHECK(whole.size() == 8);
    CHECK(split == whole);
}

TEST_CASE("velocity patterns", "[arp]")
{
    using arpe::VelocityPattern;
    const auto velocities = [](VelocityPattern pattern, int count, int cycle) {
        std::vector<int> values;
        for (int step = 0; step < count; ++step)
            values.push_back(arpe::Arpeggiator::velocityAt(pattern, step, cycle, 3));
        return values;
    };

    CHECK(velocities(VelocityPattern::Flat, 3, 4) == std::vector<int>{100, 100, 100});
    CHECK(velocities(VelocityPattern::Accent4, 5, 4) == std::vector<int>{120, 90, 90, 90, 120});
    CHECK(velocities(VelocityPattern::Accent3, 4, 4) == std::vector<int>{120, 90, 90, 120});
    CHECK(velocities(VelocityPattern::RampUp, 5, 4) == std::vector<int>{60, 80, 100, 120, 60});
    CHECK(velocities(VelocityPattern::RampDown, 4, 4) == std::vector<int>{120, 100, 80, 60});

    const auto human = velocities(VelocityPattern::Human, 500, 4);
    CHECK(human == velocities(VelocityPattern::Human, 500, 4));
    CHECK(*std::min_element(human.begin(), human.end()) == 88);
    CHECK(*std::max_element(human.begin(), human.end()) == 112);
}

TEST_CASE("position stays stable after a locate", "[arp]")
{
    arpe::ArpSettings settings;
    settings.mode = arpe::ArpMode::UpDown;
    settings.rate = arpe::GridRate::Sixteenth;
    settings.octaves = 2;

    const auto continuous = generate(settings, 0.0, 16.0, {60, 64, 67});
    const auto located = generate(settings, 7.25, 16.0, {60, 64, 67});

    std::vector<PlayedNote> tail;
    for (const auto& note : continuous)
        if (note.ppq >= 7.25)
            tail.push_back(note);

    CHECK(located == tail);

    const auto negative = generate(settings, -1.0, 0.0, {60, 64, 67});
    REQUIRE(negative.size() == 4);
    CHECK(negative[3].note == arpe::Arpeggiator::noteAt(
                                  settings.mode, arpe::Arpeggiator::buildPool(voicesOf({60, 64, 67}), settings.mode, 2),
                                  -1, settings.seed));
}

TEST_CASE("voice notes follow their waypoints into the next chord", "[arp][progression]")
{
    auto player = std::make_unique<arpe::ProgressionPlayer>();
    arpe::VoicingSettings voicing;
    voicing.voiceCount = 3;
    voicing.mode = arpe::LeadingMode::Proximity;
    player->setVoicingSettings(voicing);

    arpe::PathSettings paths;
    paths.styles.fill(arpe::PathStyle::Suspension);
    player->setPathSettings(paths);

    const auto parsed = arpe::ChordParser::parseProgression("G7 C");
    REQUIRE_FALSE(parsed.error.has_value());
    player->setProgression(parsed.progression);

    for (double ppq = 0.0; ppq < 3.9; ppq += 0.1)
        player->update(ppq);

    const auto during = player->soundingNotes(3.8);
    const auto moving = player->paths();

    player->update(4.0);
    const auto carried = player->soundingNotes(0.2);
    const auto settled = player->soundingNotes(1.5);

    REQUIRE(during.size() == 3);
    for (std::size_t voice = 0; voice < 3; ++voice)
    {
        INFO("voice " << voice);
        CHECK(during[voice] == moving[voice].from);
        if (moving[voice].resolvedStyle == arpe::PathStyle::Suspension)
            CHECK(carried[voice] == moving[voice].from);
        CHECK(settled[voice] == moving[voice].to);
    }
}
