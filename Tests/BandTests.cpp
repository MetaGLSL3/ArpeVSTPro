#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Core/Band/BassEngine.h"
#include "Core/Band/CompEngine.h"
#include "Core/Band/DrumEngine.h"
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
}

TEST_CASE("section-aware bass approaches changes and never crosses a different root", "[band][bass][section]")
{
    const arpetest::Package package{"Cmaj7:2 G7:2"};
    for (const auto style : {arpe::BassStyle::Walking, arpe::BassStyle::RootEighths, arpe::BassStyle::Funk})
    {
        arpe::BassSettings settings;
        settings.style = style;
        settings.intensity = 1.0f;
        settings.sectionAware = true;
        arpe::BassBar notes;
        arpe::BassEngine::planBar(settings, *package.data, 0, notes);
        REQUIRE(notes.size() > 0);
        for (const auto& note : notes)
        {
            const double end = note.ppq + static_cast<double>(note.length);
            const auto span = arpe::ProgressionTimeline::at(package.data->progression, note.ppq);
            if (end > span.end + kEpsilon)
                CHECK(pitchClassOf(package.chordAt(note.ppq).bass) ==
                      pitchClassOf(package.chordAt(end).bass));
        }
    }
}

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

TEST_CASE("every comp voicing type gives its exact notes for Dm7, G7 and Cmaj7", "[band][comp]")
{
    using arpe::CompVoicing;
    const std::map<std::string, std::map<CompVoicing, std::vector<int>>> expected{
        {"Dm7",
         {{CompVoicing::Shell, {62, 65, 72}},
          {CompVoicing::RootlessA, {53, 57, 60, 64}},
          {CompVoicing::RootlessB, {60, 64, 65, 69}},
          {CompVoicing::Close, {62, 65, 69, 72}},
          {CompVoicing::Drop2, {57, 62, 65, 72}},
          {CompVoicing::Quartal, {50, 55, 60, 65}},
          {CompVoicing::Triad, {62, 65, 69}}}},
        {"G7",
         {{CompVoicing::Shell, {55, 59, 65}},
          {CompVoicing::RootlessA, {59, 62, 65, 69}},
          {CompVoicing::RootlessB, {53, 57, 59, 62}},
          {CompVoicing::Close, {55, 59, 62, 65}},
          {CompVoicing::Drop2, {62, 67, 71, 77}},
          {CompVoicing::Quartal, {59, 64, 69, 74}},
          {CompVoicing::Triad, {55, 59, 62}}}},
        {"Cmaj7",
         {{CompVoicing::Shell, {60, 64, 71}},
          {CompVoicing::RootlessA, {64, 67, 71, 74}},
          {CompVoicing::RootlessB, {59, 62, 64, 67}},
          {CompVoicing::Close, {60, 64, 67, 71}},
          {CompVoicing::Drop2, {55, 60, 64, 71}},
          {CompVoicing::Quartal, {52, 57, 62, 67}},
          {CompVoicing::Triad, {60, 64, 67}}}},
    };

    for (const auto& [name, voicings] : expected)
    {
        const arpetest::Package package{name};
        const auto& chord = package.data->progression.slots[0].chord;
        REQUIRE(voicings.size() == static_cast<std::size_t>(arpe::kCompVoicingCount));
        for (const auto& [type, notes] : voicings)
        {
            const auto placed =
                arpe::CompEngine::place(chord, type, arpe::CompSettings::kDefaultLow, arpe::CompSettings::kDefaultHigh);
            INFO(name << " voicing " << static_cast<int>(type));
            CHECK(std::vector<int>(placed.begin(), placed.end()) == notes);
        }
    }
}

TEST_CASE("every comp note stays in the comp range and belongs to its chord or tensions", "[band][comp]")
{
    const std::vector<std::pair<int, int>> ranges{{48, 79}, {40, 64}, {72, 96}, {60, 70}};
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        for (int voicing = 0; voicing < arpe::kCompVoicingCount; ++voicing)
            for (int pattern = 0; pattern < arpe::kCompPatternCount; ++pattern)
                for (const auto& [low, high] : ranges)
                {
                    arpe::CompSettings settings;
                    settings.voicing = static_cast<arpe::CompVoicing>(voicing);
                    settings.pattern = static_cast<arpe::CompPattern>(pattern);
                    settings.low = low;
                    settings.high = high;
                    settings.density = 1.0f;
                    int normalizedLow = low;
                    int normalizedHigh = high;
                    arpe::CompEngine::normalizeRange(normalizedLow, normalizedHigh);
                    auto engine = std::make_unique<arpe::CompEngine>();
                    int count = 0;
                    engine->generate(
                        settings, *package.data, 0.0, settings.meter.barStart(16), [&](const arpe::CompNote& note) {
                            ++count;
                            INFO(text << " voicing " << voicing << " pattern " << pattern << " range " << low << "-"
                                      << high << " ppq " << note.ppq);
                            CHECK(note.pitch >= normalizedLow);
                            CHECK(note.pitch <= normalizedHigh);
                            const double barEnd = settings.meter.barStart(settings.meter.barIndex(note.ppq) + 1);
                            const auto belongs = [&](const arpe::Chord& chord) {
                                const auto colours =
                                    static_cast<std::uint16_t>(arpe::pitchClassMask(chord) | arpe::tensionMask(chord));
                                return ((colours >> pitchClassOf(note.pitch)) & 1u) != 0;
                            };
                            const bool anticipation = note.ppq + 0.5 >= barEnd - kEpsilon;
                            CHECK((belongs(package.chordAt(note.ppq)) ||
                                   (anticipation && belongs(package.chordAt(barEnd)))));
                        });
                    CHECK(count > 0);
                }
    }
}

TEST_CASE("comp voicings move at most three semitones per voice on average", "[band][comp]")
{
    for (int voicing = 0; voicing < arpe::kCompVoicingCount; ++voicing)
    {
        double motion = 0.0;
        int voices = 0;
        for (const auto& text : arpetest::corpusProgressions())
        {
            const arpetest::Package package{text};
            arpe::CompSettings settings;
            settings.voicing = static_cast<arpe::CompVoicing>(voicing);
            auto engine = std::make_unique<arpe::CompEngine>();
            engine->prepare(settings, *package.data);
            const auto slots = static_cast<int>(package.data->progression.slots.size());
            for (int slot = 1; slot < slots; ++slot)
            {
                const auto& before = engine->voicingOf(slot - 1);
                const auto& after = engine->voicingOf(slot);
                if (before.size() != after.size())
                    continue;
                for (std::size_t voice = 0; voice < after.size(); ++voice)
                    motion += std::abs(after[voice] - before[voice]);
                voices += static_cast<int>(after.size());
            }
        }
        INFO("voicing " << voicing << " motion " << motion / voices);
        REQUIRE(voices > 0);
        CHECK(motion / voices <= 3.0);
    }
}

TEST_CASE("comp anticipation occurs only at density 50 percent or more", "[band][comp][section]")
{
    const arpetest::Package package{"Cmaj7 G7"};
    for (const float density : {0.0f, 0.25f, 0.5f, 1.0f})
    {
        arpe::CompSettings settings;
        settings.pattern = arpe::CompPattern::PopEighths;
        settings.density = density;
        settings.sectionAware = true;
        arpe::CompEngine engine;
        arpe::CompBar notes;
        engine.prepare(settings, *package.data);
        engine.planBar(settings, *package.data, 0, notes);
        const bool hasAnticipation =
            std::any_of(notes.begin(), notes.end(), [](const arpe::CompNote& note) {
                return std::abs(note.ppq - 3.5) < kEpsilon;
            });
        CHECK(hasAnticipation == (density >= 0.5f));
    }
}

TEST_CASE("comp patterns follow the style, the density and stay the same for every block size", "[band][comp]")
{
    CHECK(arpe::CompEngine::resolve(arpe::CompPattern::FollowStyle, arpe::ImprovStyle::Bebop) ==
          arpe::CompPattern::SwingComp);
    CHECK(arpe::CompEngine::resolve(arpe::CompPattern::FollowStyle, arpe::ImprovStyle::Latin) ==
          arpe::CompPattern::Bossa);
    CHECK(arpe::CompEngine::resolve(arpe::CompPattern::FollowStyle, arpe::ImprovStyle::Pop) ==
          arpe::CompPattern::PopEighths);
    CHECK(arpe::CompEngine::resolve(arpe::CompPattern::Stabs, arpe::ImprovStyle::Pop) == arpe::CompPattern::Stabs);

    const arpetest::Package package{"Dm7:2 G7:2 Cmaj7 A7b9"};
    for (int pattern = 0; pattern < arpe::kCompPatternCount; ++pattern)
    {
        arpe::CompSettings settings;
        settings.pattern = static_cast<arpe::CompPattern>(pattern);
        const auto collect = [&](float density, double step, double from) {
            settings.density = density;
            auto engine = std::make_unique<arpe::CompEngine>();
            std::vector<std::pair<double, int>> notes;
            for (double start = from; start < 64.0; start += step)
                engine->generate(settings, *package.data, start, std::min(64.0, start + step),
                                 [&](const arpe::CompNote& note) { notes.emplace_back(note.ppq, note.pitch); });
            return notes;
        };
        INFO("pattern " << pattern);
        const auto whole = collect(0.5f, 64.0, 0.0);
        CHECK(collect(0.5f, 0.37, 0.0) == whole);
        auto tail = whole;
        std::erase_if(tail, [](const auto& note) { return note.first < 40.0; });
        CHECK(collect(0.5f, 0.5, 40.0) == tail);
        CHECK(collect(0.0f, 64.0, 0.0).size() <= whole.size());
        CHECK(collect(1.0f, 64.0, 0.0).size() >= whole.size());
    }
}

TEST_CASE("the comp part plays its voicings on its channel", "[band][comp][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    rig.onlyPart("");
    rig.set(arpe::ParameterIds::part(arpe::PartId::Comp, arpe::PartField::Enabled), 1.0f);
    rig.set(arpe::ParameterIds::compPattern, static_cast<float>(arpe::CompPattern::Sustained));
    rig.runSeconds(8.0);

    constexpr int kCompChannel = 5;
    REQUIRE(rig.noteOnCount() >= 12);
    CHECK(rig.noteOnChannels() == std::set<int>{kCompChannel});
    for (const auto& event : rig.events)
        if (event.isNoteOn)
        {
            CHECK(event.note >= arpe::CompSettings::kDefaultLow);
            CHECK(event.note <= arpe::CompSettings::kDefaultHigh);
        }
}

namespace
{
using HitSet = std::set<std::pair<int, int>>;

void addEvery(HitSet& hits, int note, int step, int count, int offset = 0)
{
    for (int index = 0; index < count; ++index)
        hits.insert({offset + index * step, note});
}

void addTicks(HitSet& hits, int note, std::initializer_list<int> ticks)
{
    for (const int tick : ticks)
        hits.insert({tick, note});
}

HitSet swungTicks(int note)
{
    HitSet hits;
    addTicks(hits, note, {0, 8, 12, 20, 24, 32, 36, 44});
    return hits;
}

HitSet drumHits(arpe::DrumGroove groove, float complexity, std::int64_t bar = 0)
{
    arpe::DrumSettings settings;
    settings.groove = groove;
    settings.complexity = complexity;
    settings.fillBars = 16;
    arpe::DrumBar notes;
    arpe::DrumEngine::planBar(settings, bar, notes);
    HitSet hits;
    for (const auto& note : notes)
    {
        const double ticks = (note.ppq - settings.meter.barStart(bar)) * arpe::GrooveLibrary::kTicksPerQuarter;
        hits.insert({static_cast<int>(std::lround(ticks)), note.pitch});
    }
    return hits;
}
}

TEST_CASE("every groove plays its exact core hits in 4/4", "[band][drums]")
{
    using namespace arpe::GmDrum;
    using arpe::DrumGroove;
    std::map<DrumGroove, HitSet> expected;

    auto& swing = expected[DrumGroove::Swing];
    addTicks(swing, kRide, {0, 12, 20, 24, 36, 44});
    addTicks(swing, kPedalHat, {12, 36});

    auto& brushes = expected[DrumGroove::JazzBrushes];
    addTicks(brushes, kSnare, {0, 12, 20, 24, 36, 44});
    addTicks(brushes, kPedalHat, {12, 36});

    auto& bossa = expected[DrumGroove::Bossa];
    addEvery(bossa, kClosedHat, 6, 8);
    addTicks(bossa, kKick, {0, 18, 24, 42});
    addTicks(bossa, kSideStick, {0, 9, 18, 30});

    auto& samba = expected[DrumGroove::Samba];
    addEvery(samba, kShaker, 3, 16);
    addTicks(samba, kKick, {0, 12, 24, 36});
    addTicks(samba, kSideStick, {0, 15, 27, 36});

    auto& funk = expected[DrumGroove::Funk];
    addEvery(funk, kClosedHat, 6, 8);
    addTicks(funk, kKick, {0, 9, 33});
    addTicks(funk, kSnare, {12, 36});

    for (const auto groove : {DrumGroove::Pop, DrumGroove::Rock})
    {
        auto& hits = expected[groove];
        addEvery(hits, kClosedHat, 6, 8);
        addTicks(hits, kKick, {0, 24});
        addTicks(hits, kSnare, {12, 36});
    }

    auto& halfTime = expected[DrumGroove::HalfTime];
    addEvery(halfTime, kClosedHat, 6, 8);
    addTicks(halfTime, kKick, {0});
    addTicks(halfTime, kSnare, {24});

    auto& shuffle = expected[DrumGroove::Shuffle];
    shuffle = swungTicks(kClosedHat);
    addTicks(shuffle, kKick, {0, 24});
    addTicks(shuffle, kSnare, {12, 36});

    auto& ballad = expected[DrumGroove::Ballad];
    addEvery(ballad, kClosedHat, 6, 8);
    addTicks(ballad, kKick, {0});
    addTicks(ballad, kSideStick, {12, 36});

    auto& loFi = expected[DrumGroove::LoFi];
    loFi = swungTicks(kClosedHat);
    addTicks(loFi, kKick, {0, 30});
    addTicks(loFi, kSnare, {12, 36});

    auto& ambient = expected[DrumGroove::AmbientPulse];
    addEvery(ambient, kShaker, 6, 8);
    addTicks(ambient, kKick, {0});

    REQUIRE(expected.size() == static_cast<std::size_t>(arpe::kDrumGrooveCount - 1));
    for (const auto& [groove, hits] : expected)
    {
        INFO("groove " << static_cast<int>(groove));
        CHECK(drumHits(groove, 0.0f) == hits);
        const auto busy = drumHits(groove, 1.0f);
        CHECK(std::includes(busy.begin(), busy.end(), hits.begin(), hits.end()));
    }
    CHECK(drumHits(DrumGroove::Funk, 1.0f).size() > expected[DrumGroove::Funk].size());
    CHECK(arpe::GrooveLibrary::resolve(DrumGroove::FollowStyle, arpe::ImprovStyle::Latin) == DrumGroove::Bossa);
    CHECK(arpe::GrooveLibrary::resolve(DrumGroove::FollowStyle, arpe::ImprovStyle::Bebop) == DrumGroove::Swing);
    CHECK(arpe::GrooveLibrary::resolve(DrumGroove::Samba, arpe::ImprovStyle::Bebop) == DrumGroove::Samba);
}

TEST_CASE("every groove has a bar for every meter", "[band][drums]")
{
    for (int groove = 0; groove < arpe::kDrumGrooveCount; ++groove)
        for (int kind = 0; kind < arpe::kMeterCount; ++kind)
        {
            const arpe::Meter meter{static_cast<arpe::MeterKind>(kind)};
            arpe::GrooveBar bar;
            arpe::GrooveLibrary::bar(static_cast<arpe::DrumGroove>(groove), meter, bar);
            INFO("groove " << groove << " meter " << kind);
            REQUIRE(bar.size() > 0);
            CHECK(arpe::GrooveLibrary::ticksPerBar(meter) ==
                  static_cast<int>(std::lround(meter.beatsPerBar() * arpe::GrooveLibrary::kTicksPerQuarter)));
            bool kickOnDownbeat = false;
            for (const auto& hit : bar)
            {
                CHECK(hit.tick >= 0);
                CHECK(hit.tick < arpe::GrooveLibrary::ticksPerBar(meter));
                CHECK(hit.velocity > 0);
                kickOnDownbeat = kickOnDownbeat || (hit.tick == 0 && hit.note == arpe::GmDrum::kKick);
            }
            CHECK(kickOnDownbeat);
        }
}

TEST_CASE("fills play only on fill bars and a crash follows each fill", "[band][drums]")
{
    const std::set<int> toms{arpe::GmDrum::kHighFloorTom, arpe::GmDrum::kLowTom, arpe::GmDrum::kLowMidTom,
                             arpe::GmDrum::kHighTom};
    for (const int fillBars : {4, 8, 16})
        for (const float complexity : {0.0f, 0.5f, 1.0f})
        {
            arpe::DrumSettings settings;
            settings.groove = arpe::DrumGroove::Swing;
            settings.fillBars = fillBars;
            settings.complexity = complexity;
            for (std::int64_t bar = 0; bar < 64; ++bar)
            {
                arpe::DrumBar notes;
                arpe::DrumEngine::planBar(settings, bar, notes);
                const double start = settings.meter.barStart(bar);
                bool tom = false;
                bool crash = false;
                int fillNotes = 0;
                for (const auto& note : notes)
                {
                    tom = tom || toms.contains(note.pitch);
                    crash = crash || (note.pitch == arpe::GmDrum::kCrash && note.ppq == start);
                    if (note.ppq >= start + arpe::DrumEngine::fillStart(settings) &&
                        (toms.contains(note.pitch) || note.pitch == arpe::GmDrum::kSnare))
                        ++fillNotes;
                }
                const bool fill = (bar + 1) % fillBars == 0;
                INFO("fill every " << fillBars << " complexity " << complexity << " bar " << bar);
                CHECK(arpe::DrumEngine::isFillBar(settings, bar) == fill);
                if (!fill)
                    CHECK_FALSE(tom);
                else
                    CHECK(fillNotes >= 2);
                CHECK(crash == (bar > 0 && bar % fillBars == 0));
            }
        }
}

TEST_CASE("drum notes play on channel 10 unless the part channel is changed", "[band][drums][processor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr int kDrumChannel = 10;
    constexpr int kForcedChannel = 7;
    for (const int routing : {0, 1, 2, -1})
    {
        arpetest::PluginRig rig;
        rig.onlyPart("");
        rig.set(arpe::ParameterIds::part(arpe::PartId::Drums, arpe::PartField::Enabled), 1.0f);
        rig.set(arpe::ParameterIds::drumGroove, static_cast<float>(arpe::DrumGroove::Rock));
        if (routing >= 0)
            rig.set(arpe::ParameterIds::routing, static_cast<float>(routing));
        else
        {
            rig.set(arpe::ParameterIds::routing, static_cast<float>(arpe::MidiRouting::Custom));
            rig.set(arpe::ParameterIds::part(arpe::PartId::Drums, arpe::PartField::Channel),
                    static_cast<float>(kForcedChannel));
        }
        rig.runSeconds(4.0);
        INFO("routing " << routing);
        REQUIRE(rig.noteOnCount() >= 16);
        CHECK(rig.noteOnChannels() == std::set<int>{routing >= 0 ? kDrumChannel : kForcedChannel});
    }
}
