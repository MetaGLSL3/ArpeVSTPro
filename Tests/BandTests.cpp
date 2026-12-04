#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "Core/Band/BassEngine.h"
#include "ImprovCorpus.h"
#include "PluginRig.h"

namespace
{
constexpr double kEpsilon = 1.0e-9;
constexpr int kPitchClassCount = 12;

struct Onset
{
    double beat;
    double length;
};

std::vector<arpe::BassNote> barOf(const arpetest::Package& package, arpe::BassStyle style, std::int64_t bar = 0)
{
    arpe::BassSettings settings;
    settings.style = style;
    arpe::BassBar notes;
    arpe::BassEngine::planBar(settings, *package.data, bar, notes);
    return {notes.begin(), notes.end()};
}

std::vector<arpe::BassNote> render(const arpetest::Package& package, const arpe::BassSettings& settings, double start,
                                   double end, double step)
{
    std::vector<arpe::BassNote> notes;
    for (double from = start; from < end; from += step)
        arpe::BassEngine::generate(settings, *package.data, from, std::min(end, from + step),
                                   [&](const arpe::BassNote& note) { notes.push_back(note); });
    return notes;
}

int pitchClassOf(int pitch)
{
    return pitch % kPitchClassCount;
}
} // namespace

TEST_CASE("walking bass plays one note per beat with roots on chord starts and approaches before changes",
          "[band][bass]")
{
    constexpr int kBars = 32;
    for (const char* text : {"Dm7 G7 Cmaj7 A7b9", "Dm7:2 G7:2 Cmaj7 Fmaj7:2 Bb7:2 Ebmaj7"})
    {
        const arpetest::Package package{text};
        arpe::BassSettings settings;
        settings.style = arpe::BassStyle::Walking;
        const double end = settings.meter.barStart(kBars);
        const auto notes = render(package, settings, 0.0, end, 4.0);
        INFO("progression " << text);
        REQUIRE(notes.size() == static_cast<std::size_t>(end));

        for (std::size_t index = 0; index < notes.size(); ++index)
        {
            const auto& note = notes[index];
            CHECK(std::abs(note.ppq - static_cast<double>(index)) < kEpsilon);
            CHECK(std::abs(note.length - 1.0f) < 1.0e-6f);
            CHECK(note.pitch >= settings.low);
            CHECK(note.pitch <= settings.high);

            const auto span = arpe::ProgressionTimeline::at(package.data->progression, note.ppq);
            if (std::abs(span.start - note.ppq) < kEpsilon)
                CHECK(pitchClassOf(note.pitch) == package.chordAt(note.ppq).bass);
            if (index + 1 < notes.size() && std::abs(span.end - notes[index + 1].ppq) < kEpsilon &&
                std::abs(span.start - note.ppq) > kEpsilon)
            {
                const int distance = std::abs(note.pitch - notes[index + 1].pitch);
                CHECK((distance == 1 || distance == 7));
            }
        }
    }
}

TEST_CASE("a slash chord puts its bass note on the downbeat", "[band][bass]")
{
    const arpetest::Package package{"C/E G"};
    for (const auto style : {arpe::BassStyle::Walking, arpe::BassStyle::TwoFeel, arpe::BassStyle::RootEighths,
                             arpe::BassStyle::Bossa, arpe::BassStyle::Funk})
    {
        const auto notes = barOf(package, style);
        REQUIRE_FALSE(notes.empty());
        CHECK(notes.front().ppq == 0.0);
        CHECK(pitchClassOf(notes.front().pitch) == 4);
    }
}

TEST_CASE("every bass pattern plays its exact rhythm over one bar of C", "[band][bass]")
{
    const arpetest::Package package{"C"};
    const std::map<arpe::BassStyle, std::vector<Onset>> expected{
        {arpe::BassStyle::Walking, {{0.0, 1.0}, {1.0, 1.0}, {2.0, 1.0}, {3.0, 1.0}}},
        {arpe::BassStyle::TwoFeel, {{0.0, 2.0}, {2.0, 2.0}}},
        {arpe::BassStyle::RootEighths,
         {{0.0, 0.5}, {0.5, 0.5}, {1.0, 0.5}, {1.5, 0.5}, {2.0, 0.5}, {2.5, 0.5}, {3.0, 0.5}, {3.5, 0.5}}},
        {arpe::BassStyle::Bossa, {{0.0, 1.5}, {1.5, 2.0}, {3.5, 0.5}}},
        {arpe::BassStyle::Tumbao, {{1.5, 1.5}, {3.0, 2.5}}},
        {arpe::BassStyle::Funk,
         {{0.0, 0.5},
          {0.75, 0.25},
          {1.25, 0.25},
          {1.5, 0.5},
          {2.5, 0.25},
          {2.75, 0.25},
          {3.0, 0.5},
          {3.5, 0.25},
          {3.75, 0.25}}},
        {arpe::BassStyle::Pedal, {{0.0, 4.0}}},
    };
    REQUIRE(expected.size() == static_cast<std::size_t>(arpe::kBassStyleCount - 1));

    for (const auto& [style, onsets] : expected)
    {
        const auto notes = barOf(package, style);
        INFO("style " << static_cast<int>(style));
        REQUIRE(notes.size() == onsets.size());
        for (std::size_t index = 0; index < notes.size(); ++index)
        {
            CHECK(std::abs(notes[index].ppq - onsets[index].beat) < kEpsilon);
            CHECK(std::abs(static_cast<double>(notes[index].length) - onsets[index].length) < kEpsilon);
            CHECK(notes[index].pitch >= arpe::BassSettings::kDefaultLow);
            CHECK(notes[index].pitch <= arpe::BassSettings::kDefaultHigh);
        }
    }

    const auto funk = barOf(package, arpe::BassStyle::Funk);
    std::set<int> intervals;
    bool ghost = false;
    for (const auto& note : funk)
    {
        intervals.insert((note.pitch - funk.front().pitch + kPitchClassCount * 4) % kPitchClassCount);
        ghost = ghost || note.velocity == arpe::BassEngine::kGhostVelocity;
    }
    CHECK(intervals == std::set<int>{0, 10});
    CHECK(ghost);
    for (const auto& note : barOf(package, arpe::BassStyle::RootEighths))
        CHECK(pitchClassOf(note.pitch) == 0);
}

TEST_CASE("follow style picks the bass pattern of the improvisation style", "[band][bass]")
{
    CHECK(arpe::BassEngine::resolve(arpe::BassStyle::FollowStyle, arpe::ImprovStyle::Bebop) ==
          arpe::BassStyle::Walking);
    CHECK(arpe::BassEngine::resolve(arpe::BassStyle::FollowStyle, arpe::ImprovStyle::Latin) == arpe::BassStyle::Bossa);
    CHECK(arpe::BassEngine::resolve(arpe::BassStyle::FollowStyle, arpe::ImprovStyle::Funk) == arpe::BassStyle::Funk);
    CHECK(arpe::BassEngine::resolve(arpe::BassStyle::FollowStyle, arpe::ImprovStyle::Rock) ==
          arpe::BassStyle::RootEighths);
    CHECK(arpe::BassEngine::resolve(arpe::BassStyle::FollowStyle, arpe::ImprovStyle::Ambient) ==
          arpe::BassStyle::Pedal);
    CHECK(arpe::BassEngine::resolve(arpe::BassStyle::Tumbao, arpe::ImprovStyle::Ambient) == arpe::BassStyle::Tumbao);
}

TEST_CASE("the bass line is the same for every block size and after a jump", "[band][bass]")
{
    const arpetest::Package package{"Dm7:2 G7:2 Cmaj7 C/E A7b9"};
    for (int style = 0; style < arpe::kBassStyleCount; ++style)
    {
        arpe::BassSettings settings;
        settings.style = static_cast<arpe::BassStyle>(style);
        settings.seed = 77;
        const auto whole = render(package, settings, 0.0, 64.0, 64.0);
        const auto blocks = render(package, settings, 0.0, 64.0, 0.37);
        REQUIRE(whole.size() == blocks.size());
        for (std::size_t index = 0; index < whole.size(); ++index)
        {
            CHECK(whole[index].ppq == blocks[index].ppq);
            CHECK(whole[index].pitch == blocks[index].pitch);
        }

        const auto jumped = render(package, settings, 40.0, 64.0, 0.5);
        std::vector<arpe::BassNote> tail;
        for (const auto& note : whole)
            if (note.ppq >= 40.0)
                tail.push_back(note);
        REQUIRE(tail.size() == jumped.size());
        for (std::size_t index = 0; index < tail.size(); ++index)
            CHECK(tail[index].pitch == jumped[index].pitch);
    }
}

TEST_CASE("the bass part plays on its channel inside its range below the voices", "[band][bass][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    rig.onlyPart(arpetest::Ids::voicesOn);
    rig.set(arpe::ParameterIds::part(arpe::PartId::Bass, arpe::PartField::Enabled), 1.0f);
    rig.set(arpe::ParameterIds::bassStyle, static_cast<float>(arpe::BassStyle::Walking));
    rig.runSeconds(8.0);

    constexpr int kBassChannel = 4;
    int bassNotes = 0;
    std::map<arpetest::NoteKey, int> counts;
    for (const auto& event : rig.events)
    {
        auto& count = counts[{event.channel, event.note}];
        count += event.isNoteOn ? 1 : -1;
        REQUIRE(count >= 0);
        if (!event.isNoteOn)
            continue;
        if (event.channel == kBassChannel)
        {
            ++bassNotes;
            CHECK(event.note >= arpe::BassSettings::kDefaultLow);
            CHECK(event.note <= arpe::BassSettings::kDefaultHigh);
        }
        else
        {
            CHECK(event.note > arpe::BassSettings::kDefaultHigh);
        }
    }
    CHECK(bassNotes >= 12);
}
