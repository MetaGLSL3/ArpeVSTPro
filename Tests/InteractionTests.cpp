#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <tuple>
#include <vector>

#include "Core/Theory/ChordParser.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Improv/ImprovEngine.h"
#include "AllocationGuard.h"
#include "Core/Improv/ExpressionStage.h"
#include "Core/Improv/ImprovMetrics.h"
#include "Core/Improv/InteractionListener.h"
#include "Core/Improv/NoteAudit.h"
#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Random.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::ExpressionEvent;
using arpe::ExpressionEventKind;
using arpe::ExpressionStage;
using arpe::InteractionMode;
using arpe::LeadEvent;
using arpe::StageTiming;

constexpr double kSamplesPerQuarter = 24000.0;
constexpr double kSampleRate = 48000.0;
constexpr int kTicksPerBeat = 12;
constexpr int kSmallBlock = 32;
constexpr int kLargeBlock = 512;
constexpr std::size_t kMaxLeadEventsPerBlock = 64;
constexpr const char* kProgression = "Dm7 G7 Cmaj7 Cmaj7";

struct Lead
{
    double on = 0.0;
    double off = 0.0;
    int note = 0;
};

std::int64_t sampleOf(double ppq)
{
    return static_cast<std::int64_t>(std::llround(ppq * kSamplesPerQuarter));
}

std::vector<LeadEvent> timeline(const std::vector<Lead>& leads)
{
    std::vector<LeadEvent> events;
    for (const Lead& lead : leads)
    {
        events.push_back({sampleOf(lead.on), static_cast<std::uint8_t>(lead.note), 100, true});
        events.push_back({sampleOf(lead.off), static_cast<std::uint8_t>(lead.note), 0, false});
    }
    std::stable_sort(events.begin(), events.end(), [](const LeadEvent& a, const LeadEvent& b) {
        return a.sample != b.sample ? a.sample < b.sample : !a.on && b.on;
    });
    return events;
}

arpe::PhraseRequest exactRequest(const arpetest::Package& package, InteractionMode mode)
{
    auto request = package.request();
    request.settings.swing = 0.0;
    request.settings.humanize = 0.0f;
    request.settings.feelMilliseconds = 0.0f;
    request.settings.expression = false;
    request.settings.interaction = mode;
    return request;
}

std::vector<ExpressionEvent> run(const arpe::PhraseRequest& request, const std::vector<Lead>& leads, int blockSize,
                                 double beats)
{
    const auto events = timeline(leads);
    const auto stage = std::make_unique<ExpressionStage>();
    StageTiming timing;
    timing.samplesPerQuarter = kSamplesPerQuarter;
    timing.sampleRate = kSampleRate;

    const std::int64_t total = sampleOf(beats);
    std::size_t next = 0;
    std::vector<ExpressionEvent> output;
    auto block = std::make_unique<ExpressionStage::Events>();
    for (std::int64_t start = 0; start < total; start += blockSize)
    {
        const auto size = static_cast<int>(std::min<std::int64_t>(blockSize, total - start));
        const std::size_t first = next;
        while (next < events.size() && events[next].sample < start + size)
            ++next;
        block->clear();
        stage->render(request, timing, start, size, events.data() + first, static_cast<int>(next - first), *block);
        for (const auto& event : *block)
        {
            REQUIRE(event.sample >= start);
            REQUIRE(event.sample < start + size);
            output.push_back(event);
        }
    }
    return output;
}

std::vector<ExpressionEvent> noteOns(const std::vector<ExpressionEvent>& events)
{
    std::vector<ExpressionEvent> ons;
    for (const auto& event : events)
        if (event.kind == ExpressionEventKind::NoteOn)
            ons.push_back(event);
    return ons;
}

std::vector<arpe::AuditNote> auditNotesOf(const std::vector<ExpressionEvent>& events)
{
    struct ActiveNote
    {
        std::size_t index;
        std::int64_t sample;
    };

    std::array<std::vector<ActiveNote>, arpe::kMidiNoteCount> active;
    std::vector<arpe::AuditNote> notes;
    for (const ExpressionEvent& event : events)
    {
        auto& pitches = active[static_cast<std::size_t>(event.data)];
        if (event.kind == ExpressionEventKind::NoteOn)
        {
            notes.push_back({static_cast<double>(event.sample) / kSamplesPerQuarter, 0.0, event.data});
            pitches.push_back({notes.size() - 1, event.sample});
        }
        else if (event.kind == ExpressionEventKind::NoteOff && !pitches.empty())
        {
            const ActiveNote note = pitches.front();
            notes[note.index].length = static_cast<double>(event.sample - note.sample) / kSamplesPerQuarter;
            pitches.erase(pitches.begin());
        }
    }
    return notes;
}

bool leadHeldAt(const std::vector<Lead>& leads, std::int64_t sample)
{
    return std::any_of(leads.begin(), leads.end(), [&](const Lead& lead) {
        return sampleOf(lead.on) <= sample && sample < sampleOf(lead.off);
    });
}

bool releasesEveryNote(const std::vector<ExpressionEvent>& events, std::int64_t settledBefore)
{
    std::array<std::vector<std::int64_t>, arpe::kMidiNoteCount> open{};
    for (const auto& event : events)
    {
        auto& starts = open[event.data];
        if (event.kind == ExpressionEventKind::NoteOn)
            starts.push_back(event.sample);
        else if (event.kind == ExpressionEventKind::NoteOff && !starts.empty())
            starts.erase(starts.begin());
    }
    return std::all_of(open.begin(), open.end(), [&](const std::vector<std::int64_t>& starts) {
        return std::all_of(starts.begin(), starts.end(), [&](std::int64_t start) { return start >= settledBefore; });
    });
}

using EventKey = std::tuple<std::int64_t, int, int, int, int>;

std::vector<EventKey> keysOf(const std::vector<ExpressionEvent>& events)
{
    std::vector<EventKey> keys;
    for (const auto& event : events)
        keys.emplace_back(event.sample, static_cast<int>(event.kind), event.data, event.value, event.rank);
    std::sort(keys.begin(), keys.end());
    return keys;
}

std::vector<Lead> phraseAt(double start, const std::vector<double>& offsets, double length, int firstNote)
{
    std::vector<Lead> leads;
    int note = firstNote;
    for (const double offset : offsets)
    {
        leads.push_back({start + offset, start + offset + length, note});
        note += 2;
    }
    return leads;
}

std::vector<Lead> chordToneMelody(const arpetest::Package& package, double from, double to)
{
    std::vector<Lead> leads;
    int index = 0;
    for (double beat = from; beat < to; beat += 1.0, ++index)
    {
        const auto mask = arpe::pitchClassMask(package.chordAt(beat));
        std::vector<int> tones;
        for (int pitch = 72; pitch < 84; ++pitch)
            if ((mask >> (pitch % 12) & 1u) != 0)
                tones.push_back(pitch);
        REQUIRE_FALSE(tones.empty());
        leads.push_back({beat, beat + 0.75, tones[static_cast<std::size_t>(index) % tones.size()]});
    }
    return leads;
}
}

TEST_CASE("lead notes follow the mode, the channel and the split", "[improv][interaction]")
{
    arpe::ImprovSettings settings;
    CHECK_FALSE(arpe::InteractionListener::isLeadNote(1, 72, settings, false));

    settings.interaction = InteractionMode::Listen;
    CHECK(arpe::InteractionListener::isLeadNote(1, 30, settings, false));
    CHECK(arpe::InteractionListener::isLeadNote(16, 72, settings, false));
    CHECK_FALSE(arpe::InteractionListener::isLeadNote(1, 59, settings, true));
    CHECK(arpe::InteractionListener::isLeadNote(1, 60, settings, true));

    settings.leadChannel = 3;
    CHECK(arpe::InteractionListener::isLeadNote(3, 72, settings, true));
    CHECK_FALSE(arpe::InteractionListener::isLeadNote(4, 72, settings, true));
    CHECK_FALSE(arpe::InteractionListener::isLeadNote(4, 72, settings, false));
}

TEST_CASE("the listener keeps the last 256 lead notes in order", "[improv][interaction]")
{
    arpe::InteractionListener listener;
    constexpr int kPlayed = 300;
    for (int index = 0; index < kPlayed; ++index)
    {
        const auto sample = static_cast<std::int64_t>(index) * 100;
        listener.noteOn(sample, index * 0.5, 40 + index % 40, 90);
        if (index + 1 < kPlayed)
            listener.noteOff(sample + 50, index * 0.5 + 0.25, 40 + index % 40);
    }
    REQUIRE(listener.size() == arpe::InteractionListener::kCapacity);
    CHECK(listener.at(0).onSample == (kPlayed - arpe::InteractionListener::kCapacity) * 100);
    CHECK(listener.at(listener.size() - 1).held);
    CHECK_FALSE(listener.at(0).held);
    CHECK(std::abs(listener.at(0).offPpq - listener.at(0).onPpq - 0.25) < 1.0e-9);

    CHECK(listener.soundingAt(29925));
    CHECK_FALSE(listener.soundingAt(29875));
    CHECK(listener.activeWithin(29875, 100));
    CHECK(listener.onsetBetween(29800, 29900));
    CHECK_FALSE(listener.onsetBetween(29900, 29950));
    std::array<int, 4> pitches{};
    CHECK(listener.soundingPitches(29960, pitches.data(), 4) == 1);
    CHECK(pitches[0] == 40 + (kPlayed - 1) % 40);
}

TEST_CASE("call and response plays alone, rests during the call and answers with its rhythm", "[improv][interaction]")
{
    const arpetest::Package package{kProgression};
    const auto request = exactRequest(package, InteractionMode::CallAndResponse);
    const std::vector<double> firstRhythm{0.0, 0.5, 1.0, 2.0, 3.0};
    const std::vector<double> secondRhythm{0.0, 1.0, 1.5, 2.5};
    auto leads = phraseAt(4.0, firstRhythm, 0.4, 72);
    const auto second = phraseAt(20.0, secondRhythm, 0.45, 74);
    leads.insert(leads.end(), second.begin(), second.end());

    const auto ons = noteOns(run(request, leads, kLargeBlock, 40.0));
    REQUIRE_FALSE(ons.empty());
    for (const auto& on : ons)
        REQUIRE_FALSE(leadHeldAt(leads, on.sample));

    struct Call
    {
        double start;
        double end;
        const std::vector<double>* rhythm;
        double next;
    };
    const std::array<Call, 2> calls{Call{4.0, 7.4, &firstRhythm, 20.0}, Call{20.0, 22.95, &secondRhythm, 40.0}};
    for (const Call& call : calls)
    {
        std::vector<int> answerTicks;
        std::int64_t answerStart = -1;
        for (const auto& on : ons)
        {
            if (on.sample <= sampleOf(call.end) || on.sample >= sampleOf(call.next))
                continue;
            answerStart = answerStart < 0 ? on.sample : answerStart;
            if (on.sample > answerStart + sampleOf(call.rhythm->back()))
                break;
            answerTicks.push_back(static_cast<int>(
                std::llround(static_cast<double>(on.sample - answerStart) / kSamplesPerQuarter * kTicksPerBeat)));
        }
        REQUIRE(answerStart >= 0);
        CHECK(answerStart >= sampleOf(call.end + 1.0));
        CHECK(answerStart <= sampleOf(call.end + 2.0));

        std::vector<int> callTicks;
        for (const double offset : *call.rhythm)
            callTicks.push_back(static_cast<int>(std::llround(offset * kTicksPerBeat)));
        const double similarity = arpe::ImprovMetrics::rhythmicSimilarity(callTicks.data(), callTicks.size(),
                                                                          answerTicks.data(), answerTicks.size());
        CHECK(similarity >= 0.5);
    }
    const auto alone = std::count_if(ons.begin(), ons.end(), [](const ExpressionEvent& on) {
        return on.sample < sampleOf(4.0) || on.sample >= sampleOf(30.0);
    });
    CHECK(alone > 0);
}

TEST_CASE("call and response develops rather than repeats the captured melody", "[improv][interaction]")
{
    const arpetest::Package package{"Cmaj7 Cmaj7 Cmaj7 Cmaj7"};
    auto request = exactRequest(package, InteractionMode::CallAndResponse);
    request.settings.safety = arpe::ImprovSafety::Strict;
    const std::vector<Lead> leads{{0.0, 0.4, 60}, {1.0, 1.4, 64}, {2.0, 2.4, 67}, {3.0, 3.4, 72}};
    const std::array<int, 4> call{60, 64, 67, 72};

    for (std::uint64_t seed = 1; seed <= 4; ++seed)
    {
        request.settings.seed = seed;
        const auto ons = noteOns(run(request, leads, kLargeBlock, 12.0));
        std::vector<int> answer;
        for (int beat = 5; beat < 9; ++beat)
        {
            const auto response = std::find_if(ons.begin(), ons.end(), [beat](const ExpressionEvent& on) {
                return on.sample >= sampleOf(static_cast<double>(beat)) &&
                       on.sample < sampleOf(static_cast<double>(beat) + 0.25);
            });
            REQUIRE(response != ons.end());
            answer.push_back(response->data);
        }

        INFO("seed " << seed);
        CHECK_FALSE(std::equal(answer.begin(), answer.end(), call.begin()));
    }

    const std::vector<Lead> singleNoteCall{{0.0, 0.4, 60}};
    for (std::uint64_t seed = 1; seed <= 8; ++seed)
    {
        request.settings.seed = seed;
        const auto ons = noteOns(run(request, singleNoteCall, kSmallBlock, 4.0));
        const auto answer = std::find_if(ons.begin(), ons.end(), [](const ExpressionEvent& on) {
            return on.sample >= sampleOf(2.0) && on.sample < sampleOf(2.25);
        });
        INFO("single note seed " << seed);
        REQUIRE(answer != ons.end());
        CHECK(answer->data != singleNoteCall.front().note);
    }
}

TEST_CASE("overlapping leads interrupt stale responses until the next answer boundary", "[improv][interaction]")
{
    const arpetest::Package package{"Cmaj7 Cmaj7 Dm7 G7"};
    auto request = exactRequest(package, InteractionMode::CallAndResponse);
    request.settings.safety = arpe::ImprovSafety::Strict;
    const std::vector<Lead> leads{{4.0, 6.0, 72}, {4.5, 5.5, 72}, {5.0, 6.4, 76},
                                  {8.5, 8.9, 74}, {9.5, 9.9, 76}, {10.5, 10.9, 79}};
    const auto events = run(request, leads, kSmallBlock, 20.0);
    const auto ons = noteOns(events);
    arpe::SafetyContext safety;
    safety.source = package.data.get();
    safety.style = request.style.style;
    safety.safety = arpe::ImprovSafety::Strict;
    safety.low = request.settings.low;
    safety.high = request.settings.high;
    safety.meter = request.settings.meter;
    int answeredOnNewChord = 0;

    for (const auto& on : ons)
    {
        REQUIRE_FALSE((on.sample >= sampleOf(8.5) && on.sample < sampleOf(12.0)));
        if (on.sample >= sampleOf(12.0) && on.sample < sampleOf(16.0))
        {
            ++answeredOnNewChord;
            const double beat = static_cast<double>(on.sample) / kSamplesPerQuarter;
            const auto allowed = safety.masksAt(beat).allowed;
            CHECK((allowed >> (on.data % 12) & 1u) != 0);
        }
    }

    CHECK(answeredOnNewChord > 0);
}

TEST_CASE("trade keeps the improviser inside its own blocks", "[improv][interaction]")
{
    const arpetest::Package package{kProgression};
    auto request = package.request();
    request.settings.interaction = InteractionMode::Trade;
    request.settings.tradeBars = 4;
    const auto leads = phraseAt(1.0, {0.0, 1.0, 1.5, 3.0, 4.0, 6.0, 8.0, 9.5, 11.0}, 0.5, 70);

    const auto ons = noteOns(run(request, leads, kLargeBlock, 64.0));
    int developed = 0;
    int planned = 0;
    for (const auto& on : ons)
    {
        const double beat = static_cast<double>(on.sample) / kSamplesPerQuarter;
        const bool ownBlock = (beat >= 16.0 && beat < 32.0) || (beat >= 48.0 && beat < 64.0);
        REQUIRE(ownBlock);
        developed += beat < 32.0 ? 1 : 0;
        planned += beat >= 48.0 ? 1 : 0;
    }
    CHECK(developed > 0);
    CHECK(planned > 0);
}

TEST_CASE("harmony doubles every lead note with a chord tone below and solos while the player rests", "[improv][interaction]")
{
    const arpetest::Package package{kProgression};
    const auto leads = chordToneMelody(package, 0.0, 32.0);
    for (const auto interval : {arpe::HarmonyInterval::Third, arpe::HarmonyInterval::Sixth})
    {
        auto request = exactRequest(package, InteractionMode::Harmony);
        request.settings.harmony = interval;
        const auto events = run(request, leads, kSmallBlock, 44.0);
        const auto ons = noteOns(events);
        REQUIRE(ons.size() > leads.size());
        CHECK(ons[leads.size()].sample >= sampleOf(leads.back().off + 1.0));
        for (std::size_t index = 0; index < leads.size(); ++index)
        {
            const Lead& lead = leads[index];
            const auto& on = ons[index];
            CHECK(on.sample == sampleOf(lead.on));
            const int distance = lead.note - on.data;
            CHECK(((distance >= 3 && distance <= 4) || (distance >= 8 && distance <= 9)));
            const auto mask = arpe::pitchClassMask(package.chordAt(lead.on));
            CHECK((mask >> (on.data % 12) & 1u) != 0);
            const bool released = std::any_of(events.begin(), events.end(), [&](const ExpressionEvent& event) {
                return event.kind == ExpressionEventKind::NoteOff && event.data == on.data &&
                       event.sample == sampleOf(lead.off);
            });
            CHECK(released);
        }
    }
}

TEST_CASE("listen keeps away from the player and thins out while the player plays", "[improv][interaction]")
{
    const arpetest::Package package{kProgression};
    std::vector<Lead> leads;
    constexpr double kFrom = 8.0;
    constexpr double kTo = 40.0;
    for (double beat = kFrom; beat < kTo; beat += 1.0)
        leads.push_back({beat, beat + 0.9, 70 + static_cast<int>(beat) % 8});

    int listening = 0;
    int ignoring = 0;
    for (std::uint64_t seed = 1; seed <= 4; ++seed)
    {
        auto request = exactRequest(package, InteractionMode::Listen);
        request.settings.seed = seed;
        request.settings.density = 0.8f;
        const auto events = run(request, leads, kLargeBlock, 48.0);
        CHECK(releasesEveryNote(events, sampleOf(kTo + 4.0)));
        for (const auto& on : noteOns(events))
        {
            for (const Lead& lead : leads)
                if (sampleOf(lead.on) <= on.sample && on.sample < sampleOf(lead.off))
                    REQUIRE(std::abs(on.data - lead.note) > 6);
            const double beat = static_cast<double>(on.sample) / kSamplesPerQuarter;
            listening += beat >= kFrom && beat < kTo ? 1 : 0;
        }

        request.settings.interaction = InteractionMode::Off;
        for (const auto& on : noteOns(run(request, leads, kLargeBlock, 48.0)))
        {
            const double beat = static_cast<double>(on.sample) / kSamplesPerQuarter;
            ignoring += beat >= kFrom && beat < kTo ? 1 : 0;
        }
    }
    INFO("listening " << listening << " ignoring " << ignoring);
    REQUIRE(ignoring > 40);
    CHECK(listening <= ignoring / 2);
}

TEST_CASE("interaction output does not depend on the block size", "[improv][interaction]")
{
    const arpetest::Package package{kProgression};
    auto leads = phraseAt(4.0, {0.0, 0.5, 1.0, 2.0, 3.0, 3.5}, 0.6, 72);
    const auto later = phraseAt(18.25, {0.0, 0.75, 1.5, 2.0, 4.5}, 1.1, 75);
    leads.insert(leads.end(), later.begin(), later.end());
    const auto melody = chordToneMelody(package, 36.0, 44.0);
    leads.insert(leads.end(), melody.begin(), melody.end());

    for (const auto mode : {InteractionMode::Listen, InteractionMode::CallAndResponse, InteractionMode::Trade,
                            InteractionMode::Harmony})
    {
        auto request = package.request();
        request.settings.interaction = mode;
        request.settings.tradeBars = 2;
        request.settings.expression = true;
        const auto small = keysOf(run(request, leads, kSmallBlock, 48.0));
        const auto large = keysOf(run(request, leads, kLargeBlock, 48.0));
        INFO("mode " << static_cast<int>(mode));
        CHECK_FALSE(small.empty());
        CHECK(small == large);
        CHECK(small == keysOf(run(request, leads, kSmallBlock, 48.0)));
    }
}

TEST_CASE("generated interaction notes pass an independent strict audit", "[improv][interaction][wrongnote]")
{
    const arpetest::Package package{"Cmaj7 Cmaj7 Dm7 G7"};
    const auto leads = chordToneMelody(package, 0.0, 12.0);
    for (const auto mode : {InteractionMode::Listen, InteractionMode::CallAndResponse, InteractionMode::Trade,
                            InteractionMode::Harmony})
    {
        auto request = exactRequest(package, mode);
        request.settings.safety = arpe::ImprovSafety::Strict;
        request.settings.tradeBars = 4;
        request.settings.seed = 2024;
        const auto generated = auditNotesOf(run(request, leads, kSmallBlock, 40.0));
        REQUIRE_FALSE(generated.empty());

        arpe::AuditSettings settings;
        settings.style = request.style.style;
        settings.level = arpe::ImprovSafety::Strict;
        settings.low = request.settings.low;
        settings.high = request.settings.high;
        const auto report =
            arpe::NoteAudit::run(generated.data(), generated.size(), *package.data, nullptr, 0, settings);
        INFO("interaction mode " << static_cast<int>(mode));
        CHECK(report.total == static_cast<int>(generated.size()));
        CHECK(std::all_of(report.wrongNotes.begin(), report.wrongNotes.end(), [](int count) { return count == 0; }));
    }
}

TEST_CASE("improviser repairs against an already sounding band part", "[improv][interaction][wrongnote]")
{
    const arpetest::Package package{"Cmaj7 Cmaj7 Dm7 G7"};
    auto request = exactRequest(package, InteractionMode::Off);
    request.settings.safety = arpe::ImprovSafety::Strict;
    const arpe::SoundingNote bass{0.0, 40.0, 70, arpe::PartId::Bass};
    request.soundingNotes = &bass;
    request.soundingCount = 1;
    const auto leads = phraseAt(0.0, {0.0}, 0.25, 72);
    const auto generated = auditNotesOf(run(request, leads, kSmallBlock, 32.0));
    REQUIRE_FALSE(generated.empty());

    arpe::AuditSettings settings;
    settings.style = request.style.style;
    settings.level = arpe::ImprovSafety::Strict;
    settings.low = request.settings.low;
    settings.high = request.settings.high;
    const auto report =
        arpe::NoteAudit::run(generated.data(), generated.size(), *package.data, &bass, 1, settings);
    CHECK(std::all_of(report.wrongNotes.begin(), report.wrongNotes.end(), [](int count) { return count == 0; }));

    for (const auto& note : generated)
    {
        if (note.ppq + note.length <= bass.ppq || note.ppq >= bass.ppq + bass.length)
            continue;
        const int distance = std::abs(note.pitch - bass.pitch);
        CHECK(((distance == 0 || distance >= 7)));
    }
}

TEST_CASE("band coordination names the part it avoids and leaves free safety untouched", "[improv][interaction]")
{
    const arpetest::Package package{"Cmaj7 Cmaj7 Dm7 G7"};
    auto request = exactRequest(package, InteractionMode::Off);
    const arpe::SoundingNote comp{0.0, 40.0, 72, arpe::PartId::Comp};
    const auto leads = phraseAt(0.0, {0.0}, 0.25, 72);
    const auto alone = auditNotesOf(run(request, leads, kSmallBlock, 32.0));

    request.soundingNotes = &comp;
    request.soundingCount = 1;
    request.settings.safety = arpe::ImprovSafety::Free;
    const auto freeWithBand = auditNotesOf(run(request, leads, kSmallBlock, 32.0));
    REQUIRE(freeWithBand.size() == alone.size());
    for (std::size_t index = 0; index < alone.size(); ++index)
        CHECK(freeWithBand[index].pitch == alone[index].pitch);

    request.settings.safety = arpe::ImprovSafety::Strict;
    const auto stage = std::make_unique<ExpressionStage>();
    const auto block = std::make_unique<ExpressionStage::Events>();
    StageTiming timing;
    timing.samplesPerQuarter = kSamplesPerQuarter;
    timing.sampleRate = kSampleRate;
    for (std::int64_t start = 0; start < static_cast<std::int64_t>(32.0 * kSamplesPerQuarter); start += kSmallBlock)
    {
        block->clear();
        stage->render(request, timing, start, kSmallBlock, *block);
    }
    const auto& rejections = stage->interactionStage().rejectionsByPart();
    CHECK(rejections[arpe::indexOf(arpe::PartId::Comp)] > 0);
    CHECK(rejections[arpe::indexOf(arpe::PartId::Bass)] == 0);
}

TEST_CASE("a note moved away from the band is released at the pitch it started", "[improv][interaction]")
{
    const arpetest::Package package{"Cmaj7 Cmaj7 Dm7 G7"};
    auto request = exactRequest(package, InteractionMode::Off);
    request.settings.safety = arpe::ImprovSafety::Strict;
    const arpe::SoundingNote comp{0.0, 40.0, 72, arpe::PartId::Comp};
    request.soundingNotes = &comp;
    request.soundingCount = 1;
    const auto stage = std::make_unique<ExpressionStage>();
    const auto block = std::make_unique<ExpressionStage::Events>();
    StageTiming timing;
    timing.samplesPerQuarter = kSamplesPerQuarter;
    timing.sampleRate = kSampleRate;
    std::array<int, arpe::kMidiNoteCount> held{};
    int unmatched = 0;
    for (std::int64_t start = 0; start < static_cast<std::int64_t>(32.0 * kSamplesPerQuarter); start += kSmallBlock)
    {
        block->clear();
        stage->render(request, timing, start, kSmallBlock, *block);
        for (const auto& event : *block)
            if (event.kind == arpe::ExpressionEventKind::NoteOn)
                ++held[event.data];
            else if (event.kind == arpe::ExpressionEventKind::NoteOff && --held[event.data] < 0)
                ++unmatched;
    }
    CHECK(unmatched == 0);
    CHECK(std::count_if(held.begin(), held.end(), [](int count) { return count > 0; }) <= 1);
}

TEST_CASE("a quantised live chord update moves the solo to the new chord", "[improv][interaction]")
{
    const auto first = arpe::ChordParser::parseProgression("Cmaj7").progression.slots[0].chord;
    const auto second = arpe::ChordParser::parseProgression("Ebm7").progression.slots[0].chord;
    const auto package = arpetest::Package{"Cmaj7"};
    auto settings = exactRequest(package, InteractionMode::Off).settings;
    settings.safety = arpe::ImprovSafety::Strict;
    const auto engine = std::make_unique<arpe::ImprovEngine>();
    const auto block = std::make_unique<arpe::StageEvents>();
    StageTiming timing;
    timing.samplesPerQuarter = kSamplesPerQuarter;
    timing.sampleRate = kSampleRate;
    engine->useLiveChords(true);
    engine->setLiveChord(first);
    const auto boundary = static_cast<std::int64_t>(16.0 * kSamplesPerQuarter);
    bool updated = false;
    int checked = 0;
    for (std::int64_t start = 0; start < 2 * boundary; start += kSmallBlock)
    {
        if (!updated && start >= boundary)
        {
            engine->setLiveChord(second);
            updated = true;
        }
        block->clear();
        engine->render(settings, timing, start, kSmallBlock, nullptr, 0, nullptr, 0, *block);
        for (const auto& event : *block)
        {
            if (!updated || event.kind != arpe::ExpressionEventKind::NoteOn)
                continue;
            const auto masks = arpe::NoteSafetyGuard::masksOf(*engine->source(), 0, settings.style);
            CHECK((masks.allowed >> arpe::pitchClassOf(event.data) & 1u) != 0);
            ++checked;
        }
    }
    CHECK(checked > 0);
}

TEST_CASE("a quiet song section leaves more room than a loud one", "[improv][interaction]")
{
    arpe::SongInputs inputs;
    inputs.settings.style = arpe::ImprovStyle::Bebop;
    inputs.settings.lengthUnit = arpe::SongLengthUnit::Bars;
    inputs.settings.barsTarget = 64;
    const auto plan = std::make_unique<arpe::SongPlan>();
    arpe::SongBuilder::build(inputs, *plan);
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    const auto notesAt = [&](float intensity) {
        for (auto& section : plan->sections)
        {
            section.intensityStart = intensity;
            section.intensityEnd = intensity;
        }
        auto request = package.request();
        request.songPlan = plan.get();
        request.arcPlanning = true;
        request.settings.safety = arpe::ImprovSafety::Strict;
        std::size_t total = 0;
        const auto phrase = std::make_unique<arpe::PhrasePlan>();
        for (std::int64_t bar = 0; bar < 64;)
        {
            const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
            arpe::PhrasePlanner::plan(request, slot, *phrase);
            total += phrase->notes.size();
            bar = slot.nextStartBar;
        }
        return total;
    };
    CHECK(notesAt(0.1f) < notesAt(0.9f));
}

TEST_CASE("interaction renders 1000 input notes per second without allocating", "[improv][interaction][realtime]")
{
    const arpetest::Package package{kProgression};
    auto request = package.request();
    const auto stage = std::make_unique<ExpressionStage>();
    const auto block = std::make_unique<ExpressionStage::Events>();
    StageTiming timing;
    timing.samplesPerQuarter = kSamplesPerQuarter;
    timing.sampleRate = kSampleRate;

    constexpr int kSeconds = 12;
    constexpr int kNotesPerBlock = 12;
    constexpr std::array<InteractionMode, 4> kModes{InteractionMode::Listen, InteractionMode::CallAndResponse,
                                                    InteractionMode::Trade, InteractionMode::Harmony};
    const auto samplesPerMode = static_cast<std::int64_t>(kSampleRate) * kSeconds / static_cast<std::int64_t>(kModes.size());
    std::array<LeadEvent, kMaxLeadEventsPerBlock> leads{};
    arpe::Random random{77};

    arpe::testing::AllocationGuard::resetCount();
    std::size_t allocations = 0;
    int notes = 0;
    for (std::int64_t start = 0; start < static_cast<std::int64_t>(kSampleRate) * kSeconds; start += kLargeBlock)
    {
        request.settings.interaction = kModes[static_cast<std::size_t>(start / samplesPerMode) % kModes.size()];
        int count = 0;
        for (int index = 0; index < kNotesPerBlock; ++index)
        {
            const auto sample = start + static_cast<std::int64_t>(index) * kLargeBlock / kNotesPerBlock;
            const auto note = static_cast<std::uint8_t>(60 + random.nextInt(24));
            leads[static_cast<std::size_t>(count++)] = {sample, note, 100, true};
            leads[static_cast<std::size_t>(count++)] = {sample + 1, static_cast<std::uint8_t>(60 + random.nextInt(24)),
                                                        0, false};
            ++notes;
        }
        block->clear();
        {
            const arpe::testing::AllocationGuard guard;
            stage->render(request, timing, start, kLargeBlock, leads.data(), count, *block);
            allocations += arpe::testing::AllocationGuard::allocations();
            arpe::testing::AllocationGuard::resetCount();
        }
    }
    CHECK(notes >= 1000 * kSeconds);
    CHECK(allocations == 0);
}
