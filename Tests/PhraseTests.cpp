#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "Core/Improv/PhrasePlanner.h"
#include "Core/Random.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SongPlan.h"
#include "Core/Theory/ChordParser.h"

namespace
{
using arpe::PhrasePlan;
using arpe::PhrasePlanner;
using arpe::PhraseRequest;
using arpe::PhraseSlot;
using arpe::PhraseGoal;
using arpe::PlannedNote;

constexpr double kEpsilon = 1.0e-6;
constexpr int kBarsChecked = 400;
constexpr int kLocatePositions = 37;
constexpr int kLocateBars = 24;
constexpr double kBlockBeats = 1.0;
constexpr double kBenchmarkMicroseconds = 200.0;
constexpr int kBenchmarkRuns = 300;

const char* const kSevenths = "Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8";
const char* const kStandards = "Dm7 G7 Cmaj7 A7b9";

struct Package
{
    Package(const std::string& text)
    {
        const auto parsed = arpe::ChordParser::parseProgression(text);
        REQUIRE_FALSE(parsed.error.has_value());
        data = std::make_unique<arpe::AnalyzedProgression>();
        data->progression = parsed.progression;
        data->progression.revision = 1;
        data->analysis = arpe::KeyAnalyzer::analyze(data->progression);
    }

    PhraseRequest request() const
    {
        PhraseRequest result;
        result.source = data.get();
        result.settings.rest = 0.25f;
        result.settings.phraseBars = 2;
        result.settings.density = 0.55f;
        result.settings.seed = 4242;
        result.settings.low = 60;
        result.settings.high = 96;
        result.settings.motif = 0.0f;
        return result;
    }

    std::unique_ptr<arpe::AnalyzedProgression> data;
};

std::vector<PhrasePlan> planBars(const PhraseRequest& request, int bars)
{
    std::vector<PhrasePlan> plans;
    std::int64_t bar = 0;
    while (bar < bars)
    {
        const PhraseSlot slot = PhrasePlanner::slotAt(request.settings, bar);
        PhrasePlan plan;
        PhrasePlanner::plan(request, slot, plan);
        plans.push_back(plan);
        bar = slot.nextStartBar;
    }
    return plans;
}

using NoteKey = std::tuple<double, int, int, float>;

NoteKey keyOf(const PlannedNote& note)
{
    return {note.ppq, note.note, note.velocity, note.length};
}

std::vector<PlannedNote> runStraight(const PhraseRequest& request, double fromPpq, double toPpq,
                                     double blockBeats = kBlockBeats)
{
    PhrasePlanner planner;
    std::vector<PlannedNote> notes;
    for (double ppq = fromPpq; ppq < toPpq; ppq += blockBeats)
        planner.generate(request, ppq, std::min(ppq + blockBeats, toPpq),
                         [&](const PlannedNote& note) { notes.push_back(note); });
    return notes;
}
}

TEST_CASE("phrase slots tile the bar axis with lengths around phraseBars", "[improv][phrase]")
{
    const Package package{kStandards};
    auto request = package.request();
    request.settings.phraseBars = 4;

    std::map<int, int> lengths;
    std::int64_t bar = 0;
    int phrases = 0;
    while (bar < PhrasePlanner::kFrameBars * 200)
    {
        const PhraseSlot slot = PhrasePlanner::slotAt(request.settings, bar);
        REQUIRE(slot.startBar == bar);
        REQUIRE(slot.nextStartBar > slot.startBar);
        REQUIRE(slot.lengthBars >= 1);
        REQUIRE(slot.lengthBars <= 5);

        const double gapBeats = static_cast<double>(slot.nextStartBar - slot.startBar - slot.lengthBars) * 4.0;
        const bool frameEnd = slot.nextStartBar % PhrasePlanner::kFrameBars == 0;
        if (!frameEnd)
            CHECK(gapBeats >= 1.0 - kEpsilon);

        const PhraseSlot again = PhrasePlanner::slotAt(request.settings, slot.nextStartBar - 1);
        CHECK(again.index == slot.index);
        if (!frameEnd)
        {
            ++lengths[slot.lengthBars];
            ++phrases;
        }
        bar = slot.nextStartBar;
    }

    CHECK(lengths[3] > phrases / 10);
    CHECK(lengths[4] > lengths[3]);
    CHECK(lengths[4] > lengths[5]);
    CHECK(lengths[2] == 0);
}

TEST_CASE("phrase lengths are clamped between one and eight bars", "[improv][phrase]")
{
    const Package package{kStandards};
    auto request = package.request();
    for (const int bars : {1, 8})
    {
        request.settings.phraseBars = bars;
        for (std::int64_t bar = 0; bar < PhrasePlanner::kFrameBars * 50;)
        {
            const PhraseSlot slot = PhrasePlanner::slotAt(request.settings, bar);
            REQUIRE(slot.lengthBars >= 1);
            REQUIRE(slot.lengthBars <= 8);
            bar = slot.nextStartBar;
        }
    }

    request.settings.rest = 0.0f;
    request.settings.phraseBars = 3;
    const PhraseSlot slot = PhrasePlanner::slotAt(request.settings, 0);
    CHECK(slot.nextStartBar == slot.startBar + slot.lengthBars);
}

TEST_CASE("phrase boundaries are identical after locating to random positions", "[improv][phrase]")
{
    const Package package{kSevenths};
    auto request = package.request();
    request.arcPlanning = true;
    constexpr double kBarBeats = 4.0;
    constexpr double kStraightBars = 700;

    std::map<std::int64_t, double> boundaries;
    PhrasePlanner straight;
    for (double ppq = 0.0; ppq < kStraightBars * kBarBeats; ppq += kBlockBeats)
    {
        straight.generate(request, ppq, ppq + kBlockBeats, [](const PlannedNote&) {});
        boundaries[straight.currentPlan().slot.index] = straight.currentPlan().startPpq;
    }
    const auto reference = runStraight(request, 0.0, kStraightBars * kBarBeats);
    std::set<NoteKey> referenceKeys;
    for (const auto& note : reference)
        referenceKeys.insert(keyOf(note));

    arpe::Random random{99};
    for (int position = 0; position < kLocatePositions; ++position)
    {
        const double from = std::floor(static_cast<double>(random.nextFloat()) * (kStraightBars - 60) * kBarBeats);
        PhrasePlanner located;
        const double to = from + kLocateBars * kBarBeats;
        for (double ppq = from; ppq < to; ppq += kBlockBeats)
        {
            located.generate(request, ppq, ppq + kBlockBeats, [&](const PlannedNote& note) {
                REQUIRE(referenceKeys.count(keyOf(note)) == 1);
            });
            const auto found = boundaries.find(located.currentPlan().slot.index);
            REQUIRE(found != boundaries.end());
            REQUIRE(found->second == located.currentPlan().startPpq);
        }

        std::set<NoteKey> locatedKeys;
        for (const auto& note : runStraight(request, from, to))
            locatedKeys.insert(keyOf(note));
        for (const auto& note : reference)
            if (note.ppq >= from && note.ppq < to)
                REQUIRE(locatedKeys.count(keyOf(note)) == 1);
    }
}

TEST_CASE("structural targets are chord tones and mostly guide tones", "[improv][phrase]")
{
    int targets = 0;
    int guides = 0;
    for (const char* text : {kSevenths, kStandards, "Cmaj7 Am7 Dm7 G7 Em7 A7 Dm7 G7"})
    {
        const Package package{text};
        auto request = package.request();
        for (std::uint64_t seed = 1; seed <= 6; ++seed)
        {
            request.settings.seed = seed;
            request.settings.approach = seed % 2 == 0;
            for (const auto& plan : planBars(request, 96))
            {
                for (const auto& note : plan.notes)
                {
                    if (!note.structural)
                        continue;
                    const auto span = arpe::ProgressionTimeline::at(package.data->progression, note.ppq);
                    const auto& chord = package.data->progression.slots[static_cast<std::size_t>(span.index)].chord;
                    INFO("note " << int(note.note) << " at " << note.ppq);
                    REQUIRE((arpe::pitchClassMask(chord) >> (note.note % 12) & 1u) == 1u);
                    ++targets;
                    guides += (arpe::ChordScaleSelector::guideToneMask(chord) >> (note.note % 12) & 1u) != 0 ? 1 : 0;
                }
            }
        }
    }

    REQUIRE(targets > 200);
    INFO("guide tone share " << static_cast<double>(guides) / targets);
    CHECK(static_cast<double>(guides) >= 0.8 * targets);
}

TEST_CASE("targets exist on every chord change inside a phrase", "[improv][phrase]")
{
    const Package package{kStandards};
    auto request = package.request();
    request.settings.phraseBars = 8;
    int changes = 0;
    for (const auto& plan : planBars(request, 128))
    {
        for (double ppq = std::ceil(plan.startPpq); ppq < plan.endPpq - 1.0; ppq += 1.0)
        {
            const auto span = arpe::ProgressionTimeline::at(package.data->progression, ppq);
            if (std::abs(span.start - ppq) > kEpsilon)
                continue;
            ++changes;
            const bool found = std::any_of(plan.notes.begin(), plan.notes.end(), [&](const PlannedNote& note) {
                return note.structural && std::abs(note.ppq - ppq) < kEpsilon;
            });
            CHECK(found);
        }
    }
    CHECK(changes > 20);
}

TEST_CASE("the climax is the highest note of an arch phrase", "[improv][phrase]")
{
    const Package package{kSevenths};
    auto request = package.request();
    request.style.contourWeights = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    int checked = 0;
    for (std::uint64_t seed = 1; seed <= 8; ++seed)
    {
        request.settings.seed = seed;
        request.settings.phraseBars = 1 + static_cast<int>(seed % 4);
        for (const auto& plan : planBars(request, 128))
        {
            REQUIRE(plan.contour == arpe::Contour::Arch);
            if (plan.climaxIndex < 0)
                continue;
            int highest = 0;
            for (const auto& note : plan.notes)
                highest = std::max<int>(highest, note.note);
            const auto& climax = plan.notes[static_cast<std::size_t>(plan.climaxIndex)];
            CHECK(climax.note == highest);

            const auto span = arpe::ProgressionTimeline::at(package.data->progression, climax.ppq);
            const auto& chord = package.data->progression.slots[static_cast<std::size_t>(span.index)].chord;
            const auto& function = package.data->analysis.functions[static_cast<std::size_t>(span.index)];
            const arpe::Chord* target =
                function.resolvesTo >= 0
                    ? &package.data->progression.slots[static_cast<std::size_t>(function.resolvesTo)].chord
                    : nullptr;
            const auto classes = arpe::ChordScaleSelector::classify(
                chord, arpe::ChordScaleSelector::select(
                           chord, function, package.data->analysis.keys[static_cast<std::size_t>(span.index)], target));
            const auto noteClass = arpe::ChordScaleSelector::classOf(classes, climax.note);
            CHECK((noteClass == arpe::NoteClass::ChordTone || noteClass == arpe::NoteClass::GuideTone ||
                   noteClass == arpe::NoteClass::Tension));
            ++checked;
        }
    }
    CHECK(checked > 40);
}

TEST_CASE("no planned note leaves the improvisation range", "[improv][phrase]")
{
    const Package package{kSevenths};
    auto request = package.request();
    for (const auto& [low, high] : {std::pair{60, 96}, {48, 72}, {36, 108}, {72, 96}})
    {
        request.settings.low = low;
        request.settings.high = high;
        for (const double intensity : {0.0, 0.5, 1.0})
        {
            request.settings.intensity = static_cast<float>(intensity);
            for (std::uint64_t seed = 1; seed <= 4; ++seed)
            {
                request.settings.seed = seed;
                request.settings.density = 0.2f + 0.2f * static_cast<float>(seed);
                request.settings.approach = seed % 2 == 1;
                request.settings.chromatic = 1.0f;
                for (const auto& plan : planBars(request, 64))
                    for (const auto& note : plan.notes)
                    {
                        REQUIRE(note.note >= low);
                        REQUIRE(note.note <= high);
                    }
            }
        }
    }
}

TEST_CASE("phrases start on the downbeat or with a short pickup and end on a held tone", "[improv][phrase]")
{
    const Package package{kSevenths};
    auto request = package.request();

    request.style.pickupProbability = 0.0f;
    for (const auto& plan : planBars(request, 96))
    {
        REQUIRE(plan.notes.size() > 0);
        CHECK(plan.pickupEighths == 0);
        CHECK(plan.notes[0].ppq >= plan.startPpq - kEpsilon);
    }

    request.style.pickupProbability = 1.0f;
    request.settings.rest = 0.0f;
    for (const auto& plan : planBars(request, 96))
    {
        REQUIRE(plan.pickupEighths >= 1);
        REQUIRE(plan.pickupEighths <= 3);
        CHECK(plan.notes[0].ppq == plan.startPpq - 0.5 * plan.pickupEighths);
    }

    request.style.pickupProbability = 0.35f;
    request.settings.rest = 0.25f;
    request.style.anticipationProbability = 0.0f;
    for (const auto& plan : planBars(request, 128))
    {
        const auto& last = plan.notes[plan.notes.size() - 1];
        CHECK(last.ppq <= plan.endPpq - 1.0 + kEpsilon);
        CHECK(last.ppq + last.length >= plan.endPpq - 1.5 - kEpsilon);
        CHECK(last.length >= 1.0f - 1.0e-4f);
    }
}

TEST_CASE("an anticipation is tied over the next chord", "[improv][phrase]")
{
    const Package package{"Cmaj7:4 Fmaj7:4 G7:4 Cmaj7:4"};
    auto request = package.request();
    request.style.anticipationProbability = 1.0f;
    request.style.pickupProbability = 0.0f;
    request.settings.phraseBars = 1;
    int anticipations = 0;
    for (const auto& plan : planBars(request, 96))
    {
        const auto& last = plan.notes[plan.notes.size() - 1];
        const bool hasGap = plan.nextStartPpq > plan.endPpq + kEpsilon;
        if (hasGap && std::abs(last.ppq - (plan.endPpq - 0.5)) < kEpsilon)
        {
            ++anticipations;
            CHECK(last.ppq + last.length > plan.endPpq);
        }
    }
    CHECK(anticipations > 10);
}

TEST_CASE("planned notes are ordered, never overlap and stay inside the phrase", "[improv][phrase]")
{
    const Package package{kStandards};
    auto request = package.request();
    request.settings.density = 0.9f;
    request.settings.rate = arpe::GridRate::ThirtySecond;
    for (const auto& plan : planBars(request, 160))
    {
        REQUIRE(plan.valid);
        REQUIRE(plan.notes.size() <= static_cast<std::size_t>(arpe::kMaxPhraseNotes));
        for (std::size_t index = 0; index < plan.notes.size(); ++index)
        {
            const auto& note = plan.notes[index];
            CHECK(note.ppq >= plan.startPpq - 1.5 - kEpsilon);
            CHECK(note.ppq < plan.endPpq);
            CHECK(note.length > 0.0f);
            CHECK(note.velocity >= 1);
            if (index + 1 < plan.notes.size())
            {
                CHECK(plan.notes[index + 1].ppq > note.ppq);
                CHECK(note.ppq + note.length <= plan.notes[index + 1].ppq + 1.0e-4);
            }
        }
    }
}

TEST_CASE("target next chord approaches the target by a semitone", "[improv][phrase]")
{
    const Package package{kStandards};
    const auto fractionApproached = [&](bool approach) {
        auto request = package.request();
        request.settings.phraseBars = 8;
        request.settings.approach = approach;
        request.settings.density = 0.8f;
        int total = 0;
        int approached = 0;
        for (std::uint64_t seed = 1; seed <= 6; ++seed)
        {
            request.settings.seed = seed;
            for (const auto& plan : planBars(request, 160))
            {
                for (std::size_t index = 1; index < plan.notes.size(); ++index)
                {
                    const auto& target = plan.notes[index];
                    const auto& before = plan.notes[index - 1];
                    if (!target.structural || target.ppq <= plan.startPpq + kEpsilon ||
                        target.ppq - before.ppq > 1.0 + kEpsilon)
                        continue;
                    ++total;
                    approached += std::abs(static_cast<int>(target.note) - static_cast<int>(before.note)) == 1 ? 1 : 0;
                }
            }
        }
        REQUIRE(total > 100);
        return static_cast<double>(approached) / total;
    };

    const double forced = fractionApproached(true);
    CHECK(forced > 0.85);
    CHECK(forced > fractionApproached(false) + 0.1);
}

TEST_CASE("planning is a pure function of the request", "[improv][phrase]")
{
    const Package package{kSevenths};
    auto request = package.request();
    request.arcPlanning = true;
    const PhraseSlot slot = PhrasePlanner::slotAt(request.settings, 40);
    PhrasePlan first;
    PhrasePlan second;
    PhrasePlanner::plan(request, slot, first);
    PhrasePlanner::plan(request, slot, second);
    REQUIRE(first.notes.size() == second.notes.size());
    for (std::size_t index = 0; index < first.notes.size(); ++index)
        CHECK(first.notes[index] == second.notes[index]);

    auto other = request;
    other.settings.seed += 1;
    PhrasePlan different;
    PhrasePlanner::plan(other, PhrasePlanner::slotAt(other.settings, 40), different);
    bool same = different.notes.size() == first.notes.size();
    for (std::size_t index = 0; same && index < first.notes.size(); ++index)
        same = first.notes[index] == different.notes[index];
    CHECK_FALSE(same);
}

TEST_CASE("phrase slots carry deterministic arc goals and shape arrivals", "[improv][phrase][arc]")
{
    const Package package{kStandards};
    auto request = package.request();
    request.settings.motif = 1.0f;
    request.arcPlanning = true;
    constexpr std::array<PhraseGoal, PhrasePlanner::kPhrasesPerArc> goals{
        PhraseGoal::Establish, PhraseGoal::Develop, PhraseGoal::Intensify,
        PhraseGoal::Answer, PhraseGoal::Resolve, PhraseGoal::LeaveSpace};

    for (std::int64_t phraseIndex = -12; phraseIndex < 12; ++phraseIndex)
    {
        const auto arc = PhrasePlanner::arcFor(phraseIndex);
        const std::int64_t expectedArc = phraseIndex >= 0
                                             ? phraseIndex / PhrasePlanner::kPhrasesPerArc
                                             : (phraseIndex - PhrasePlanner::kPhrasesPerArc + 1) /
                                                   PhrasePlanner::kPhrasesPerArc;
        CHECK(arc.index == expectedArc);
        CHECK(static_cast<int>(arc.position) < PhrasePlanner::kPhrasesPerArc);
        CHECK(arc.goal == goals[arc.position]);
    }

    std::int64_t bar = 0;
    std::array<PhrasePlan, PhrasePlanner::kPhrasesPerArc> plans;
    for (std::size_t position = 0; position < plans.size(); ++position)
    {
        const PhraseSlot slot = PhrasePlanner::slotAt(request.settings, bar);
        PhrasePlanner::plan(request, slot, plans[position]);
        REQUIRE(plans[position].valid);
        CHECK(plans[position].arc == PhrasePlanner::arcFor(slot.index));
        CHECK(plans[position].arc.goal == goals[position]);
        bar = slot.nextStartBar;
    }

    for (const PhrasePlan& phrase : plans)
    {
        const double arrivalPpq = phrase.endPpq - kEpsilon;
        const auto ending = arpe::ProgressionTimeline::at(package.data->progression, arrivalPpq);
        arpe::HarmonicContext harmonic;
        REQUIRE(arpe::HarmonicContextBuilder::build(
            *package.data, nullptr, request.style.style, request.style.blueNotes, request.settings.meter,
            arrivalPpq, request.soundingNotes, request.soundingCount, harmonic));
        const arpe::Chord target = harmonic.cadenceApproach && harmonic.hasResolution
                                       ? harmonic.resolution
                                       : ending.end <= phrase.endPpq + kEpsilon && harmonic.hasNextChord
                                             ? harmonic.next
                                             : harmonic.current;
        const auto finalNote = std::find_if(phrase.notes.begin(), phrase.notes.end(),
                                            [](const PlannedNote& note) { return note.finalNote; });
        REQUIRE(finalNote != phrase.notes.end());
        INFO("phrase " << phrase.slot.index << " goal " << static_cast<int>(phrase.arc.goal)
                       << " ending " << phrase.endPpq << " pitch " << static_cast<int>(finalNote->note)
                       << " target " << static_cast<int>(target.root));
        CHECK((arpe::pitchClassMask(target) >> (finalNote->note % 12) & 1u) == 1u);
    }

    const PhrasePlan& leaveSpace = plans.back();
    REQUIRE(leaveSpace.notes.size() > 0);
    const PlannedNote& lastNote = leaveSpace.notes[leaveSpace.notes.size() - 1];
    CHECK(lastNote.ppq + lastNote.length <= leaveSpace.endPpq - PhrasePlanner::kMinimumFinalBeats + 1.0e-4);

    PhrasePlan repeated;
    PhrasePlanner::plan(request, plans[3].slot, repeated);
    CHECK(repeated.arc == plans[3].arc);
    REQUIRE(repeated.notes.size() == plans[3].notes.size());
    for (std::size_t index = 0; index < repeated.notes.size(); ++index)
        CHECK(repeated.notes[index] == plans[3].notes[index]);

    arpe::SongPlan song;
    song.totalBars = 6;
    song.targetBars = 6;
    song.end = arpe::SongEnd::Stop;
    constexpr std::array<arpe::SectionType, 6> sectionTypes{
        arpe::SectionType::Intro, arpe::SectionType::Verse, arpe::SectionType::Chorus,
        arpe::SectionType::Bridge, arpe::SectionType::Solo, arpe::SectionType::Outro};
    constexpr std::array<float, 6> intensityStarts{0.15f, 0.35f, 0.55f, 0.3f, 0.7f, 0.4f};
    constexpr std::array<float, 6> intensityEnds{0.2f, 0.5f, 0.9f, 0.55f, 0.95f, 0.1f};
    for (std::size_t index = 0; index < sectionTypes.size(); ++index)
        song.sections.push_back(arpe::SongSection{
            sectionTypes[index], 1, 0, intensityStarts[index], intensityEnds[index],
            arpe::TransitionKind::Cadence, 0});
    song.chords.push_back(arpe::SongChord{
        arpe::Chord{0, 0, arpe::ChordQuality::Major7}, 0, 0.0f, 24.0f, 0,
        arpe::SongKey{0, arpe::SongMode::Major}, {}, arpe::ChordTransition::Repeat,
        static_cast<std::uint8_t>(arpe::ScaleType::Ionian)});
    arpe::SongConductor::index(song);
    auto songRequest = request;
    songRequest.songPlan = &song;
    PhrasePlan sectionPlan;
    PhrasePlanner::plan(songRequest, PhraseSlot{3, 0, 6, 6}, sectionPlan);
    REQUIRE(sectionPlan.valid);
    CHECK(sectionPlan.arc.hasSongSection);
    CHECK(sectionPlan.arc.section == arpe::SectionType::Intro);
    for (const double arrival : {4.0, 8.0, 12.0, 16.0, 20.0})
    {
        const auto targetNote = std::find_if(
            sectionPlan.notes.begin(), sectionPlan.notes.end(),
            [arrival](const PlannedNote& note) { return std::abs(note.ppq - arrival) < kEpsilon; });
        REQUIRE(targetNote != sectionPlan.notes.end());
        CHECK(targetNote->structural);
        CHECK((arpe::pitchClassMask(song.chords[0].chord) >> (targetNote->note % 12) & 1u) == 1u);
    }

    PhrasePlan repeatedSection;
    PhrasePlanner::plan(songRequest, sectionPlan.slot, repeatedSection);
    CHECK(repeatedSection.arc == sectionPlan.arc);
    REQUIRE(repeatedSection.notes.size() == sectionPlan.notes.size());
    for (std::size_t index = 0; index < sectionPlan.notes.size(); ++index)
        CHECK(repeatedSection.notes[index] == sectionPlan.notes[index]);

    const auto fullBlocks = runStraight(songRequest, 0.0, 24.0, 1.0);
    const auto shortBlocks = runStraight(songRequest, 0.0, 24.0, 0.25);
    CHECK(shortBlocks == fullBlocks);

    for (std::size_t barIndex = 0; barIndex < sectionTypes.size(); ++barIndex)
    {
        PhrasePlan formPlan;
        const auto bar = static_cast<std::int64_t>(barIndex);
        PhrasePlanner::plan(songRequest, PhraseSlot{bar, bar, bar + 1, 1}, formPlan);
        REQUIRE(formPlan.valid);
        CHECK(formPlan.arc.hasSongSection);
        CHECK(formPlan.arc.section == sectionTypes[barIndex]);
        CHECK(formPlan.arc.sectionIndex == static_cast<int>(barIndex));
        CHECK(formPlan.arc.sectionIntensity == intensityStarts[barIndex]);
        CHECK(formPlan.arc.sectionCadence);
    }
}

TEST_CASE("the planner replans when the settings or the progression change", "[improv][phrase]")
{
    const Package package{kSevenths};
    auto request = package.request();
    request.arcPlanning = true;
    PhrasePlanner planner;
    planner.generate(request, 0.0, 1.0, [](const PlannedNote&) {});
    const int first = planner.planCount();
    planner.generate(request, 1.0, 2.0, [](const PlannedNote&) {});
    CHECK(planner.planCount() == first);

    request.settings.seed += 1;
    planner.generate(request, 2.0, 3.0, [](const PlannedNote&) {});
    CHECK(planner.planCount() == 1 + (planner.upcomingPlan().valid ? 1 : 0));

    ++package.data->progression.revision;
    planner.generate(request, 3.0, 4.0, [](const PlannedNote&) {});
    CHECK(planner.planCount() == 1 + (planner.upcomingPlan().valid ? 1 : 0));

    request.arcPlanning = false;
    planner.generate(request, 4.0, 5.0, [](const PlannedNote&) {});
    CHECK(planner.planCount() == 1 + (planner.upcomingPlan().valid ? 1 : 0));

    arpe::SongPlan song;
    song.totalBars = 8;
    song.targetBars = 8;
    song.sections.push_back(
        arpe::SongSection{arpe::SectionType::Verse, 8, 0, 0.4f, 0.6f, arpe::TransitionKind::Cadence, 0});
    song.chords.push_back(arpe::SongChord{
        arpe::Chord{0, 0, arpe::ChordQuality::Major7}, 0, 0.0f, 32.0f, 0,
        arpe::SongKey{0, arpe::SongMode::Major}, {}, arpe::ChordTransition::Repeat,
        static_cast<std::uint8_t>(arpe::ScaleType::Ionian)});
    arpe::SongConductor::index(song);
    request.arcPlanning = true;
    request.songPlan = &song;
    request.songRevision = 1;
    planner.generate(request, 8.0, 9.0, [](const PlannedNote&) {});
    REQUIRE(planner.currentPlan().arc.hasSongSection);

    song.sections[0].intensityStart = 0.9f;
    request.songRevision = 2;
    planner.generate(request, 9.0, 10.0, [](const PlannedNote&) {});
    REQUIRE(planner.currentPlan().arc.hasSongSection);
    CHECK(planner.currentPlan().arc.sectionIntensity == 0.9f);

    arpe::SongPlan replacementSong = song;
    replacementSong.sections[0].type = arpe::SectionType::Chorus;
    request.songPlan = &replacementSong;
    planner.generate(request, 10.0, 11.0, [](const PlannedNote&) {});
    REQUIRE(planner.currentPlan().arc.hasSongSection);
    CHECK(planner.currentPlan().arc.section == arpe::SectionType::Chorus);

    request.songPlan = nullptr;
    request.songRevision = 0;
    planner.generate(request, 11.0, 12.0, [](const PlannedNote&) {});
    CHECK_FALSE(planner.currentPlan().arc.hasSongSection);
}

TEST_CASE("an eight bar phrase is planned in under 200 microseconds", "[improv][phrase][benchmark]")
{
    const Package package{kSevenths};
    auto request = package.request();
    request.settings.phraseBars = 8;
    request.settings.density = 0.7f;
    request.settings.rest = 0.1f;
    request.arcPlanning = true;

    arpe::SongPlan song;
    song.totalBars = 32;
    song.targetBars = 32;
    song.end = arpe::SongEnd::Stop;
    song.sections.push_back(
        arpe::SongSection{arpe::SectionType::Verse, 32, 0, 0.35f, 0.75f, arpe::TransitionKind::Cadence, 0});
    song.chords.push_back(arpe::SongChord{
        arpe::Chord{0, 0, arpe::ChordQuality::Major7}, 0, 0.0f, 128.0f, 0,
        arpe::SongKey{0, arpe::SongMode::Major}, {}, arpe::ChordTransition::Repeat,
        static_cast<std::uint8_t>(arpe::ScaleType::Ionian)});
    arpe::SongConductor::index(song);
    request.songPlan = &song;

    PhraseSlot slot = PhrasePlanner::slotAt(request.settings, 0);
    for (std::int64_t bar = 0; bar < PhrasePlanner::kFrameBars && slot.lengthBars < 8;)
    {
        slot = PhrasePlanner::slotAt(request.settings, bar);
        bar = slot.nextStartBar;
    }
    REQUIRE(slot.lengthBars >= 7);

    auto plan = std::make_unique<PhrasePlan>();
    double best = 1.0e9;
    for (int run = 0; run < kBenchmarkRuns; ++run)
    {
        const auto begin = std::chrono::steady_clock::now();
        PhrasePlanner::plan(request, slot, *plan);
        const auto finish = std::chrono::steady_clock::now();
        best = std::min(best, std::chrono::duration<double, std::micro>(finish - begin).count());
    }
    INFO("best " << best << " us");
    CHECK(plan->valid);
    CHECK(best < kBenchmarkMicroseconds);
}

TEST_CASE("an unlocked seed gives each progression cycle its own phrases", "[improv][phrase]")
{
    const Package package{"Dm7 G7 Cmaj7 Cmaj7"};
    auto request = package.request();
    request.settings.phraseBars = 4;
    request.arcPlanning = true;
    const auto pitchesAt = [&](const arpe::PhraseRequest& phrase, std::int64_t bar) {
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(phrase, arpe::PhrasePlanner::slotAt(phrase.settings, bar), plan);
        std::vector<int> pitches;
        for (const auto& note : plan.notes)
            pitches.push_back(note.note);
        return pitches;
    };

    auto unlocked = request;
    unlocked.settings.seedLock = false;
    int differing = 0;
    for (std::int64_t bar = 0; bar < 64; bar += 4)
    {
        const auto locked = pitchesAt(request, bar);
        const auto cycled = pitchesAt(unlocked, bar);
        CHECK(cycled == pitchesAt(unlocked, bar));
        CHECK(arpe::PhrasePlanner::slotAt(request.settings, bar).startBar ==
              arpe::PhrasePlanner::slotAt(unlocked.settings, bar).startBar);
        differing += locked != cycled ? 1 : 0;
    }
    CHECK(differing >= 12);
}
