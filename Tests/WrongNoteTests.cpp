#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "AllocationGuard.h"
#include "Core/Improv/ImprovEngine.h"
#include "Core/Improv/InteractionStage.h"
#include "Core/Improv/NoteAudit.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Random.h"
#include "Core/Song/SongTemplates.h"
#include "Core/Theory/ApprovedTensions.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/ChordScaleSelector.h"

namespace
{
using arpe::ImprovSafety;
using arpe::ImprovStyle;

constexpr int kCorpusBars = 64;
constexpr int kRootCount = 12;
constexpr std::array<const char*, kRootCount> kRootNames{"C", "Db", "D", "Eb", "E", "F",
                                                         "Gb", "G", "Ab", "A", "Bb", "B"};
constexpr std::array<std::uint32_t, 2> kSeeds{11, 2024};
constexpr double kRepairRateLimit = 0.02;

struct Source
{
    explicit Source(const std::string& text)
    {
        const auto parsed = arpe::ChordParser::parseProgression(text);
        REQUIRE_FALSE(parsed.error.has_value());
        data = std::make_unique<arpe::AnalyzedProgression>();
        data->progression = parsed.progression;
        data->progression.revision = 1;
        data->analysis = arpe::KeyAnalyzer::analyze(data->progression);
    }

    std::unique_ptr<arpe::AnalyzedProgression> data;
};

std::string name(int root, int offset)
{
    return kRootNames[static_cast<std::size_t>((root + offset) % kRootCount)];
}

std::string progressionIn(int root, bool minor)
{
    if (minor)
        return name(root, 0) + "m7 " + name(root, 5) + "m7 " + name(root, 7) + "7 " + name(root, 8) + "maj7";
    return name(root, 0) + "maj7 " + name(root, 9) + "m7 " + name(root, 2) + "m7 " + name(root, 7) + "7";
}

struct Rendered
{
    std::vector<arpe::AuditNote> notes;
    int repairs = 0;
    int rests = 0;
    std::array<int, arpe::kWrongNoteKinds> repairsByFailure{};
    std::array<int, arpe::kWrongNoteKinds> restsByFailure{};
    int lineFallbackRests = 0;
};

Rendered render(const arpe::AnalyzedProgression& source, ImprovStyle style, ImprovSafety safety, std::uint32_t seed,
                int bars)
{
    arpe::PhraseRequest request;
    request.source = &source;
    request.style = arpe::styleProfile(style);
    arpe::ImprovSettings settings;
    settings.style = style;
    settings.seed = seed;
    settings.safety = safety;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    Rendered rendered;
    std::int64_t bar = 0;
    while (bar < bars)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
        rendered.repairs += plan.repairs;
        rendered.rests += plan.restsInserted;
        rendered.lineFallbackRests += plan.lineFallbackRests;
        for (std::size_t failure = 0; failure < rendered.repairsByFailure.size(); ++failure)
        {
            rendered.repairsByFailure[failure] += plan.repairsByFailure[failure];
            rendered.restsByFailure[failure] += plan.restsByFailure[failure];
        }
        for (const auto& note : plan.notes)
            rendered.notes.push_back({note.ppq, note.length, note.note});
        bar = slot.nextStartBar;
    }
    return rendered;
}

arpe::AuditReport audit(const arpe::AnalyzedProgression& source, const Rendered& rendered, ImprovStyle style,
                        ImprovSafety safety)
{
    arpe::AuditSettings settings;
    settings.style = style;
    settings.level = safety;
    const auto resolved = arpe::resolveStyleDefaults(arpe::ImprovSettings{}, arpe::styleProfile(style));
    settings.low = resolved.low;
    settings.high = resolved.high;
    return arpe::NoteAudit::run(rendered.notes.data(), rendered.notes.size(), source, nullptr, 0, settings);
}

int wrongTotal(const arpe::AuditReport& report)
{
    int total = 0;
    for (const int count : report.wrongNotes)
        total += count;
    return total;
}
}

TEST_CASE("the approved tension table has a row for every quality", "[improv][wrongnote]")
{
    for (int quality = 0; quality < arpe::kChordQualityCount; ++quality)
        CHECK(arpe::approvedTensionIntervals(static_cast<arpe::ChordQuality>(quality)) != 0);
}

arpe::AuditReport auditProgression(const arpe::AnalyzedProgression& source, ImprovStyle style, ImprovSafety safety,
                                   std::uint32_t seed, int bars, const arpe::Meter& meter = arpe::Meter{})
{
    arpe::PhraseRequest request;
    request.source = &source;
    request.style = arpe::styleProfile(style);
    arpe::ImprovSettings settings;
    settings.style = style;
    settings.seed = seed;
    settings.safety = safety;
    settings.meter = meter;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    std::vector<arpe::AuditNote> notes;
    std::int64_t bar = 0;
    while (bar < bars)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
        for (const auto& note : plan.notes)
            notes.push_back({note.ppq, note.length, note.note});
        bar = slot.nextStartBar;
    }
    arpe::AuditSettings audit;
    audit.style = style;
    audit.level = safety;
    audit.low = request.settings.low;
    audit.high = request.settings.high;
    audit.meter = meter;
    return arpe::NoteAudit::run(notes.data(), notes.size(), source, nullptr, 0, audit);
}

std::unique_ptr<arpe::AnalyzedProgression> analysed(const std::vector<arpe::ChordSlot>& slots)
{
    auto data = std::make_unique<arpe::AnalyzedProgression>();
    for (const auto& slot : slots)
        data->progression.slots.push_back(slot);
    data->progression.revision = 1;
    data->analysis = arpe::KeyAnalyzer::analyze(data->progression);
    return data;
}

TEST_CASE("the chord scale always contains every chord tone", "[improv][wrongnote]")
{
    constexpr int kIntervals = 12;
    for (int quality = 0; quality < arpe::kChordQualityCount; ++quality)
        for (int root = 0; root < kRootCount; ++root)
            for (int keyRoot = 0; keyRoot < kRootCount; ++keyRoot)
                for (const bool minor : {false, true})
                    for (int interval = 0; interval < kIntervals; ++interval)
                    {
                        arpe::Chord chord{static_cast<std::uint8_t>(root), static_cast<std::uint8_t>(root),
                                          static_cast<arpe::ChordQuality>(quality)};
                        arpe::ChordFunction function;
                        function.interval = static_cast<std::uint8_t>(interval);
                        const arpe::Key key{static_cast<std::uint8_t>(keyRoot), minor};
                        const auto scale = arpe::ChordScaleSelector::select(chord, function, key, nullptr);
                        const auto tones = arpe::pitchClassMask(chord);
                        if ((scale.mask & tones) != tones)
                            FAIL("scale misses a chord tone: quality " << quality << " root " << root);
                    }
    SUCCEED();
}

TEST_CASE("strict audit corpus has no wrong notes", "[improv][wrongnote]")
{
    int notes = 0;
    int wrong = 0;
    int repairs = 0;
    int repairTypes = 0;
    int rests = 0;
    int restTypes = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int root = 0; root < kRootCount; ++root)
            for (const bool minor : {false, true})
                for (const auto seed : kSeeds)
                {
                    const Source source{progressionIn(root, minor)};
                    const auto kind = static_cast<ImprovStyle>(style);
                    const auto rendered = render(*source.data, kind, ImprovSafety::Strict, seed, kCorpusBars);
                    const auto report = audit(*source.data, rendered, kind, ImprovSafety::Strict);
                    notes += report.total;
                    wrong += wrongTotal(report);
                    repairs += rendered.repairs;
                    for (std::size_t failure = 0; failure < rendered.repairsByFailure.size(); ++failure)
                    {
                        repairTypes += rendered.repairsByFailure[failure];
                        restTypes += rendered.restsByFailure[failure];
                    }
                    rests += rendered.rests;
                }
    CHECK(wrong == 0);
    CHECK(notes > 0);
    CHECK(static_cast<double>(repairs) / notes <= kRepairRateLimit);
    CHECK(repairTypes == repairs);
    CHECK(restTypes == rests);
}

TEST_CASE("strict generation rests when the allowed-note intersection is empty", "[improv][wrongnote]")
{
    Source source{"Cmaj7"};
    source.data->allowedLimit = 0;
    arpe::PhraseRequest request;
    request.source = source.data.get();
    request.style = arpe::styleProfile(ImprovStyle::Bebop);
    arpe::ImprovSettings settings;
    settings.safety = ImprovSafety::Strict;
    settings.low = 60;
    settings.high = 72;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    const auto slot = arpe::PhrasePlanner::slotAt(request.settings, 0);
    arpe::PhrasePlan plan;
    arpe::PhrasePlanner::plan(request, slot, plan);

    int repairTypes = 0;
    int restTypes = 0;
    for (std::size_t failure = 0; failure < plan.repairsByFailure.size(); ++failure)
    {
        repairTypes += plan.repairsByFailure[failure];
        restTypes += plan.restsByFailure[failure];
    }
    CHECK(plan.valid);
    CHECK(plan.lineFallbackRests > 0);
    CHECK(plan.notes.size() == 0);
    CHECK(repairTypes == plan.repairs);
    CHECK(restTypes == plan.restsInserted);
    CHECK(plan.restsInserted > 0);
}

TEST_CASE("strict planning stays safe through dense changes in a narrow register", "[improv][wrongnote]")
{
    Source source{"Cmaj7 Dm7 Em7 Fmaj7 G7 Am7 Bm7b5 Cmaj7"};
    for (auto& slot : source.data->progression.slots)
        slot.lengthInBeats = 0.5f;
    source.data->analysis = arpe::KeyAnalyzer::analyze(source.data->progression);

    arpe::PhraseRequest request;
    request.source = source.data.get();
    request.style = arpe::styleProfile(ImprovStyle::Bebop);
    arpe::ImprovSettings settings;
    settings.phraseBars = 1;
    settings.safety = ImprovSafety::Strict;
    settings.low = 60;
    settings.high = 64;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    request.settings.phraseBars = 1;
    request.settings.low = 60;
    request.settings.high = 64;

    std::vector<arpe::AuditNote> notes;
    for (std::int64_t bar = 0; bar < 4;)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
        for (const auto& note : plan.notes)
            notes.push_back({note.ppq, note.length, note.note});
        bar = slot.nextStartBar;
    }

    arpe::AuditSettings auditSettings;
    auditSettings.style = ImprovStyle::Bebop;
    auditSettings.level = ImprovSafety::Strict;
    auditSettings.low = request.settings.low;
    auditSettings.high = request.settings.high;
    const auto report =
        arpe::NoteAudit::run(notes.data(), notes.size(), *source.data, nullptr, 0, auditSettings);
    CHECK(wrongTotal(report) == 0);
    CHECK(report.total > 0);
}

TEST_CASE("random progressions with every chord quality stay safe", "[improv][wrongnote]")
{
    constexpr int kRuns = 10000;
    constexpr int kMinimumChords = 8;
    constexpr int kChordSpread = 25;
    constexpr int kLengthSteps = 16;
    constexpr int kFuzzBars = 6;
    constexpr int kOverrideChance = 4;
    int wrong = 0;
    for (int run = 0; run < kRuns; ++run)
    {
        arpe::Random random{static_cast<std::uint64_t>(run) * 7919u + 13u};
        std::vector<arpe::ChordSlot> slots;
        const int count = kMinimumChords + random.nextInt(kChordSpread);
        for (int index = 0; index < count; ++index)
        {
            arpe::ChordSlot slot{};
            slot.chord.root = static_cast<std::uint8_t>(random.nextInt(kRootCount));
            slot.chord.quality = static_cast<arpe::ChordQuality>(random.nextInt(arpe::kChordQualityCount));
            slot.chord.bass = random.nextInt(2) == 0 ? slot.chord.root : static_cast<std::uint8_t>(random.nextInt(kRootCount));
            slot.lengthInBeats = 0.5f * static_cast<float>(1 + random.nextInt(kLengthSteps));
            slot.scale = random.nextInt(kOverrideChance) == 0 ? static_cast<std::uint8_t>(random.nextInt(arpe::kScaleTypeCount))
                                                              : arpe::kAutomaticScale;
            slots.push_back(slot);
        }
        const auto data = analysed(slots);
        const auto style = static_cast<ImprovStyle>(random.nextInt(arpe::kImprovStyleCount));
        const arpe::Meter meter{static_cast<arpe::MeterKind>(random.nextInt(arpe::kMeterCount))};
        const auto report = auditProgression(*data, style, ImprovSafety::Strict, static_cast<std::uint32_t>(run), kFuzzBars, meter);
        wrong += wrongTotal(report);
    }
    CHECK(wrong == 0);
}

TEST_CASE("every song template stays safe in every key and style", "[improv][wrongnote]")
{
    constexpr int kTemplateBars = 8;
    int wrong = 0;
    int runs = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int section = 0; section < arpe::kSectionTypeCount; ++section)
        {
            const auto kind = static_cast<ImprovStyle>(style);
            const auto type = static_cast<arpe::SectionType>(section);
            for (int variant = 0; variant < arpe::SongTemplates::variantCount(kind, type); ++variant)
                for (int root = 0; root < kRootCount; ++root)
                    for (int mode = 0; mode < arpe::kSongModeCount; ++mode)
                    {
                        const arpe::SongKey key{static_cast<std::uint8_t>(root), static_cast<arpe::SongMode>(mode)};
                        const auto chords = arpe::SongTemplates::sectionChords(kind, type, variant, key, kTemplateBars,
                                                                              arpe::Meter{});
                        const auto data = analysed(chords);
                        wrong += wrongTotal(auditProgression(*data, kind, ImprovSafety::Strict, 5, kTemplateBars));
                        ++runs;
                    }
        }
    CHECK(runs > 0);
    CHECK(wrong == 0);
}

TEST_CASE("fast chord changes never keep a note across a change in which it is wrong", "[improv][wrongnote]")
{
    const std::array<const char*, 4> cycle{"Cmaj7", "Am7", "Dm7", "G7"};
    for (const float beats : {1.0f, 0.5f})
    {
        std::vector<arpe::ChordSlot> slots;
        for (int index = 0; index < 16; ++index)
        {
            const auto parsed = arpe::ChordParser::parseProgression(cycle[static_cast<std::size_t>(index % 4)]);
            REQUIRE_FALSE(parsed.error.has_value());
            auto slot = parsed.progression.slots[0];
            slot.lengthInBeats = beats;
            slots.push_back(slot);
        }
        const auto data = analysed(slots);
        for (int style = 0; style < arpe::kImprovStyleCount; ++style)
            for (const auto seed : kSeeds)
            {
                const auto report = auditProgression(*data, static_cast<ImprovStyle>(style), ImprovSafety::Strict, seed, 32);
                CHECK(wrongTotal(report) == 0);
            }
    }
}

TEST_CASE("resolved chromatic leaves no unresolved chromatic note", "[improv][wrongnote]")
{
    int chromatic = 0;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int root = 0; root < kRootCount; ++root)
        {
            const Source source{progressionIn(root, root % 2 == 0)};
            const auto kind = static_cast<ImprovStyle>(style);
            const auto resolved = render(*source.data, kind, ImprovSafety::ResolvedChromatic, 11, kCorpusBars);
            const auto report = audit(*source.data, resolved, kind, ImprovSafety::ResolvedChromatic);
            CHECK(report.unresolvedChromatic == 0);
            CHECK(wrongTotal(report) == 0);
            const auto strict = audit(*source.data, resolved, kind, ImprovSafety::Strict);
            for (const auto kindOfNote : {arpe::WrongNote::OutsideChord, arpe::WrongNote::Avoid,
                                          arpe::WrongNote::AcrossChange, arpe::WrongNote::OutOfRange})
                CHECK(strict.count(kindOfNote) == 0);
            chromatic += strict.count(arpe::WrongNote::Chromatic);
        }
    CHECK(chromatic >= 0);
}

TEST_CASE("live chord ties keep notes inside the intersection", "[improv][wrongnote]")
{
    const std::array<std::pair<const char*, const char*>, 3> pairs{
        {{"Cmaj7", "Am7"}, {"G7", "Bm7b5"}, {"Dm7", "F6"}}};
    for (const auto& pair : pairs)
    {
        const auto first = arpe::ChordParser::parseProgression(pair.first).progression.slots[0].chord;
        const auto second = arpe::ChordParser::parseProgression(pair.second).progression.slots[0].chord;
        for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        {
            arpe::ImprovEngine engine;
            const auto kind = static_cast<ImprovStyle>(style);
            engine.setLiveChords(first, second, kind);
            const auto* source = engine.source();
            REQUIRE(source != nullptr);
            const auto left = arpe::NoteSafetyGuard::masksOf(*source, 0, kind);
            arpe::PhraseRequest request;
            request.source = source;
            request.style = arpe::styleProfile(kind);
            arpe::ImprovSettings settings;
            settings.style = kind;
            settings.safety = ImprovSafety::Strict;
            request.settings = arpe::resolveStyleDefaults(settings, request.style);
            std::int64_t bar = 0;
            while (bar < 16)
            {
                const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
                arpe::PhrasePlan plan;
                arpe::PhrasePlanner::plan(request, slot, plan);
                for (const auto& note : plan.notes)
                    CHECK((left.allowed >> arpe::pitchClassOf(note.note) & 1u) != 0);
                bar = slot.nextStartBar;
            }
        }
    }
}

TEST_CASE("harmony notes are allowed in the chord that sounds", "[improv][wrongnote]")
{
    const Source source{"Cmaj7 Dm7 G7 Cmaj7"};
    std::array<bool, arpe::kMidiNoteCount> taken{};
    int produced = 0;
    for (const auto interval : {arpe::HarmonyInterval::Third, arpe::HarmonyInterval::Sixth})
        for (int lead = 60; lead < 90; ++lead)
            for (int beat = 0; beat < 16; ++beat)
            {
                const double ppq = beat;
                const int pitch = arpe::InteractionStage::harmonyPitch(*source.data, ppq, lead, interval, taken,
                                                                        ImprovSafety::Strict, ImprovStyle::Bebop);
                if (pitch < 0)
                    continue;
                ++produced;
                const auto span = arpe::ProgressionTimeline::at(source.data->progression, ppq);
                const auto masks = arpe::NoteSafetyGuard::masksOf(*source.data, static_cast<std::size_t>(span.index),
                                                                  ImprovStyle::Bebop);
                CHECK((masks.allowed >> arpe::pitchClassOf(pitch) & 1u) != 0);
                CHECK(std::abs(pitch - lead) <= 11);
            }
    CHECK(produced > 0);
}

TEST_CASE("a clash with a sounding note is rejected", "[improv][wrongnote]")
{
    const std::array<arpe::SoundingNote, 1> others{{{0.0, 2.0, 64, arpe::PartId::Bass}}};
    arpe::PartId source = arpe::PartId::Voices;
    CHECK(arpe::ClashChecker::clashes(0.0, 1.0, 65, others.data(), others.size(), &source));
    CHECK(source == arpe::PartId::Bass);
    CHECK(arpe::ClashChecker::clashes(0.0, 1.0, 77, others.data(), others.size()));
    CHECK_FALSE(arpe::ClashChecker::clashes(0.0, 1.0, 67, others.data(), others.size()));
    CHECK_FALSE(arpe::ClashChecker::clashes(0.0, 0.2, 65, others.data(), others.size()));
    CHECK_FALSE(arpe::ClashChecker::clashes(3.0, 1.0, 65, others.data(), others.size()));
}

TEST_CASE("ensemble audits preserve chord tones, approved tensions and blues inflection", "[improv][wrongnote]")
{
    const Source major{"Cmaj7"};
    const std::array<arpe::SoundingNote, 1> others{{{0.0, 2.0, 61, arpe::PartId::Comp}}};
    arpe::SafetyContext safety;
    safety.source = major.data.get();
    safety.safety = ImprovSafety::Strict;
    safety.low = 48;
    safety.high = 84;
    safety.others = others.data();
    safety.otherCount = others.size();
    arpe::PlannedNote chordTone{0.0, 1.0f, 60};
    CHECK(arpe::NoteSafetyGuard::classify(safety, &chordTone, 1, 0) == arpe::WrongNote::None);

    const std::array<arpe::SoundingNote, 1> tensionClash{{{0.0, 2.0, 63, arpe::PartId::Bass}}};
    safety.others = tensionClash.data();
    safety.otherCount = tensionClash.size();
    arpe::PlannedNote approvedTension{0.0, 1.0f, 62};
    CHECK(arpe::NoteSafetyGuard::classify(safety, &approvedTension, 1, 0) == arpe::WrongNote::None);

    const Source dominant{"C7"};
    const std::array<arpe::SoundingNote, 1> blueClash{{{0.0, 2.0, 64, arpe::PartId::Arp}}};
    arpe::SafetyContext blues;
    blues.source = dominant.data.get();
    blues.style = ImprovStyle::Blues;
    blues.safety = ImprovSafety::Strict;
    blues.low = safety.low;
    blues.high = safety.high;
    blues.others = blueClash.data();
    blues.otherCount = blueClash.size();
    arpe::PlannedNote blueNote{0.0, 1.0f, 63};
    CHECK(arpe::NoteSafetyGuard::classify(blues, &blueNote, 1, 0) == arpe::WrongNote::None);
}

TEST_CASE("strict repairs attribute ensemble clashes to the simultaneous part", "[improv][wrongnote]")
{
    const Source source{"Csus2"};
    const std::array<arpe::SoundingNote, 1> others{{{0.0, 2.0, 65, arpe::PartId::Bass}}};
    arpe::SafetyContext safety;
    safety.source = source.data.get();
    safety.safety = ImprovSafety::Strict;
    safety.low = 48;
    safety.high = 84;
    safety.others = others.data();
    safety.otherCount = others.size();
    arpe::PlannedNote note{0.0, 1.0f, 64};
    arpe::PartId sourcePart = arpe::PartId::Voices;

    CHECK(arpe::NoteSafetyGuard::classify(safety, &note, 1, 0, &sourcePart) == arpe::WrongNote::Clash);
    CHECK(sourcePart == arpe::PartId::Bass);

    arpe::PhrasePlan plan;
    plan.notes.push_back(note);
    const auto stats = arpe::NoteSafetyGuard::apply(safety, plan);
    CHECK(stats.clashesByPart[arpe::indexOf(arpe::PartId::Bass)] == 1);
    CHECK(stats.repairsByFailure[static_cast<std::size_t>(arpe::WrongNote::Clash) - 1] == 1);
}

TEST_CASE("the audit separates the wrong note kinds", "[improv][wrongnote]")
{
    const Source source{"Cmaj7 Fmaj7"};
    arpe::AuditSettings settings;
    settings.low = 60;
    settings.high = 90;
    const std::array<arpe::AuditNote, 5> notes{{{0.0, 1.0, 65}, {1.0, 0.5, 61}, {2.0, 1.0, 100}, {3.0, 2.0, 64},
                                                {5.0, 1.0, 62}}};
    const auto report = arpe::NoteAudit::run(notes.data(), notes.size(), *source.data, nullptr, 0, settings);
    CHECK(report.total == 5);
    CHECK(report.count(arpe::WrongNote::Avoid) >= 1);
    CHECK(report.count(arpe::WrongNote::OutOfRange) == 1);
    CHECK(wrongTotal(report) >= 3);
}

TEST_CASE("free safety keeps the 2.0.0 settings default", "[improv][wrongnote]")
{
    CHECK(arpe::ImprovSettings{}.safety == ImprovSafety::Free);
    const Source source{"Dm7 G7 Cmaj7 A7b9"};
    const auto first = render(*source.data, ImprovStyle::Bebop, ImprovSafety::Free, 3, kCorpusBars);
    const auto second = render(*source.data, ImprovStyle::Bebop, ImprovSafety::Free, 3, kCorpusBars);
    REQUIRE(first.notes.size() == second.notes.size());
    CHECK(first.repairs == 0);
    for (std::size_t index = 0; index < first.notes.size(); ++index)
        CHECK(first.notes[index].pitch == second.notes[index].pitch);
}

TEST_CASE("the guard gives the same result for the same seed", "[improv][wrongnote]")
{
    const Source source{progressionIn(2, true)};
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        const auto kind = static_cast<ImprovStyle>(style);
        const auto first = render(*source.data, kind, ImprovSafety::Strict, 77, kCorpusBars);
        const auto second = render(*source.data, kind, ImprovSafety::Strict, 77, kCorpusBars);
        REQUIRE(first.notes.size() == second.notes.size());
        CHECK(first.repairs == second.repairs);
        for (std::size_t index = 0; index < first.notes.size(); ++index)
            CHECK(first.notes[index].pitch == second.notes[index].pitch);
    }
}

TEST_CASE("the guard allocates nothing and costs under 40 microseconds on an eight bar phrase",
          "[improv][wrongnote][benchmark]")
{
    const Source source{"Dm7 G7 Cmaj7 Am7 Dm7 G7 Cmaj7 A7b9"};
    arpe::PhraseRequest request;
    request.source = source.data.get();
    request.style = arpe::styleProfile(ImprovStyle::Bebop);
    arpe::ImprovSettings settings;
    settings.phraseBars = 8;
    settings.density = 0.7f;
    settings.rest = 0.1f;
    settings.safety = ImprovSafety::Strict;
    request.settings = arpe::resolveStyleDefaults(settings, request.style);
    auto free = request;
    free.settings.safety = ImprovSafety::Free;
    auto plan = std::make_unique<arpe::PhrasePlan>();
    const auto slot = arpe::PhrasePlanner::slotAt(request.settings, 0);
    constexpr int kRuns = 200;
    constexpr double kBudgetMicroseconds = 40.0;
    const auto best = [&](const arpe::PhraseRequest& wanted) {
        double result = 1.0e9;
        for (int run = 0; run < kRuns; ++run)
        {
            const auto begin = std::chrono::steady_clock::now();
            arpe::PhrasePlanner::plan(wanted, slot, *plan);
            const auto finish = std::chrono::steady_clock::now();
            result = std::min(result, std::chrono::duration<double, std::micro>(finish - begin).count());
        }
        return result;
    };
    const double withGuard = best(request);
    const double without = best(free);
    INFO("strict " << withGuard << " us, free " << without << " us");
    CHECK(withGuard - without <= kBudgetMicroseconds);

    arpe::testing::AllocationGuard::resetCount();
    {
        const arpe::testing::AllocationGuard guard;
        arpe::PhrasePlanner::plan(request, slot, *plan);
    }
    CHECK(arpe::testing::AllocationGuard::allocations() == 0);
}
