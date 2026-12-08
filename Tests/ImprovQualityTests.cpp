#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "CorpusLoader.h"
#include "QualityHarness.h"
#include "Core/Theory/ChordParser.h"

namespace
{
using arpe::ImprovStyle;
using arpe::testing::Gate;
using arpe::testing::QualityTotals;
using arpe::testing::RenderedLine;

constexpr int kCorpusBars = 64;
constexpr int kMatrixBars = 16;
constexpr std::uint64_t kFirstGateSeed = 1;
constexpr std::uint64_t kGateSeeds = 4;
constexpr std::uint64_t kFirstSoakSeed = kFirstGateSeed + kGateSeeds;
constexpr std::uint64_t kSoakSeeds = 32;
constexpr int kRoots = 12;
constexpr double kBoundTolerance = 1.0e-9;
constexpr std::array<std::pair<int, int>, 2> kRanges{{{60, 72}, {36, 108}}};
constexpr std::array<const char*, kRoots> kRootNames{"C", "Db", "D", "Eb", "E", "F",
                                                     "Gb", "G", "Ab", "A", "Bb", "B"};

struct Bound
{
    Gate gate = Gate::Count;
    bool minimum = true;
    std::vector<double> values;
};

struct Gates
{
    std::vector<Bound> style;
    std::vector<Bound> perCase;
};

Gate gateNamed(const std::string& name)
{
    for (std::size_t index = 0; index < arpe::testing::kGateCount; ++index)
        if (name == arpe::testing::kGateNames[index])
            return static_cast<Gate>(index);
    return Gate::Count;
}

Gates loadGates()
{
    constexpr std::size_t kHeaderFields = 3;
    Gates gates;
    std::ifstream file{ARPE_IMPROV_GATES};
    REQUIRE(file.is_open());
    std::string line;
    while (std::getline(file, line))
    {
        const auto fields = arpe::testing::split(line, '|');
        REQUIRE(fields.size() > kHeaderFields);
        Bound bound;
        bound.gate = gateNamed(fields[1]);
        INFO("gate line " << line);
        REQUIRE(bound.gate != Gate::Count);
        REQUIRE((fields[2] == "min" || fields[2] == "max"));
        bound.minimum = fields[2] == "min";
        for (std::size_t field = kHeaderFields; field < fields.size(); ++field)
            bound.values.push_back(std::stod(fields[field]));
        const bool perStyle = fields[0] == "style";
        REQUIRE(bound.values.size() == (perStyle ? arpe::kImprovStyleCount : 1));
        (perStyle ? gates.style : gates.perCase).push_back(std::move(bound));
    }
    return gates;
}

std::vector<std::string> violationsOf(const QualityTotals& totals, const std::vector<Bound>& bounds,
                                      std::size_t column)
{
    std::vector<std::string> violations;
    for (const auto& bound : bounds)
    {
        if (!totals.measured(bound.gate))
            continue;
        const double value = totals.value(bound.gate);
        const double limit = bound.values[column];
        const bool failed = bound.minimum ? value < limit - kBoundTolerance : value > limit + kBoundTolerance;
        if (failed)
            violations.push_back(std::string{arpe::testing::kGateNames[static_cast<std::size_t>(bound.gate)]} +
                                 (bound.minimum ? " below " : " above ") + std::to_string(limit) + " at " +
                                 std::to_string(value));
    }
    return violations;
}

std::string joined(const std::vector<std::string>& lines)
{
    std::string text;
    for (const auto& line : lines)
        text += line + "; ";
    return text;
}

struct SafetyCount
{
    int notes = 0;
    int wrong = 0;
    int outOfRange = 0;

    void add(const QualityTotals& totals) noexcept
    {
        notes += totals.notes;
        wrong += totals.wrongNotes;
        outOfRange += totals.outOfRange;
    }
};

std::unique_ptr<arpe::AnalyzedProgression> analysed(const std::vector<arpe::ChordSlot>& slots)
{
    auto data = std::make_unique<arpe::AnalyzedProgression>();
    for (const auto& slot : slots)
        data->progression.slots.push_back(slot);
    data->progression.revision = 1;
    data->analysis = arpe::KeyAnalyzer::analyze(data->progression);
    return data;
}

std::vector<arpe::ChordSlot> parsedSlots(const std::string& text)
{
    const auto parsed = arpe::ChordParser::parseProgression(text);
    INFO("progression " << text << (parsed.error.has_value() ? " is invalid" : ""));
    REQUIRE_FALSE(parsed.error.has_value());
    return {parsed.progression.slots.begin(), parsed.progression.slots.end()};
}

QualityTotals measureCase(const arpe::PhraseRequest& request, int bars, const std::vector<int>& cadenceBars = {})
{
    return arpe::testing::measureLine(arpe::testing::renderLine(request, bars), request, bars, cadenceBars);
}

void checkCorpusGates(std::uint64_t firstSeed, std::uint64_t seeds, bool checkCases)
{
    const auto corpus = arpe::testing::loadCorpus();
    const auto gates = loadGates();
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
    {
        const auto kind = static_cast<ImprovStyle>(style);
        const auto column = static_cast<std::size_t>(style);
        QualityTotals total;
        for (const auto& entry : corpus)
            for (std::uint64_t seed = firstSeed; seed < firstSeed + seeds; ++seed)
            {
                const auto strict = arpe::testing::qualityRequest(*entry.data, kind, seed, entry.meter);
                const auto totals = measureCase(strict, kCorpusBars, entry.cadenceBars);
                INFO("style " << style << " progression " << entry.name << " key " << entry.key << ' ' << entry.mode
                              << " seed " << seed << " meter " << static_cast<int>(entry.meter.kind()));
                INFO("first flagged note: " << totals.trace);
                CHECK(totals.wrongNotes == 0);
                CHECK(totals.outOfRange == 0);
                if (checkCases)
                {
                    const auto violations = violationsOf(totals, gates.perCase, 0);
                    INFO(joined(violations));
                    CHECK(violations.empty());
                }
                total.add(totals);

                auto chromatic = arpe::testing::qualityRequest(*entry.data, kind, seed, entry.meter,
                                                               arpe::ImprovSafety::ResolvedChromatic);
                chromatic.settings.chromatic = 1.0f;
                const auto approaches = measureCase(chromatic, kCorpusBars);
                CHECK(approaches.wrongNotes == 0);
                CHECK(approaches.outOfRange == 0);
                const auto index = static_cast<std::size_t>(Gate::ApproachResolution);
                total.gates[index].add(approaches.gates[index].part, approaches.gates[index].whole);
            }
        const auto violations = violationsOf(total, gates.style, column);
        INFO("style " << style << ": " << joined(violations));
        CHECK(violations.empty());
    }
}

struct LineBuilder
{
    RenderedLine line;
    int phrase = 0;

    void add(double ppq, double length, int pitch)
    {
        line.notes.push_back({ppq, length, pitch, phrase, true, false});
    }
};

bool reports(const std::vector<std::string>& violations, const std::string& gate)
{
    return std::any_of(violations.begin(), violations.end(),
                       [&gate](const std::string& violation) { return violation.rfind(gate + ' ', 0) == 0; });
}
}

TEST_CASE("quality gates hold for every style, progression and seed", "[improv][quality]")
{
    checkCorpusGates(kFirstGateSeed, kGateSeeds, true);
}

TEST_CASE("quality gates hold over thirty-two further seeds", "[improv][quality][soak]")
{
    checkCorpusGates(kFirstSoakSeed, kSoakSeeds, false);
}

TEST_CASE("strict lines stay safe in every key, mode, meter and register", "[improv][quality]")
{
    SafetyCount safety;
    for (int style = 0; style < arpe::kImprovStyleCount; ++style)
        for (int root = 0; root < kRoots; ++root)
            for (const bool minor : {false, true})
            {
                const auto name = [root](int offset) {
                    return std::string{kRootNames[static_cast<std::size_t>((root + offset) % kRoots)]};
                };
                const auto text = minor ? name(0) + "m7 " + name(5) + "m7 " + name(7) + "7b9 " + name(0) + "m6"
                                        : name(0) + "maj7 " + name(9) + "m7 " + name(2) + "m7 " + name(7) + "7";
                const auto data = analysed(parsedSlots(text));
                for (int meter = 0; meter < arpe::kMeterCount; ++meter)
                    for (const auto& [low, high] : kRanges)
                    {
                        auto request = arpe::testing::qualityRequest(
                            *data, static_cast<ImprovStyle>(style), static_cast<std::uint64_t>(root) + 1,
                            arpe::Meter{static_cast<arpe::MeterKind>(meter)});
                        request.settings.low = low;
                        request.settings.high = high;
                        const auto totals = measureCase(request, kMatrixBars);
                        INFO("style " << style << " progression " << text << " meter " << meter << " range " << low
                                      << '-' << high);
                        CHECK(totals.wrongNotes == 0);
                        CHECK(totals.outOfRange == 0);
                        CHECK(totals.notes > 0);
                        safety.add(totals);
                    }
            }
    CHECK(safety.wrong == 0);
    CHECK(safety.outOfRange == 0);
}

TEST_CASE("strict lines stay safe on adversarial harmony", "[improv][quality]")
{
    std::vector<std::pair<std::string, std::vector<arpe::ChordSlot>>> cases;
    std::string everyQuality;
    for (const auto& definition : arpe::kChordQualities)
        everyQuality += "C" + std::string{definition.symbol} + ' ';
    cases.emplace_back("every chord quality", parsedSlots(everyQuality));
    cases.emplace_back("slash basses", parsedSlots("C/E D7/F# Bb/C F/G Am7/D Ebmaj7/Bb G7/Db Cm6/A"));
    cases.emplace_back("modulation", parsedSlots("Cmaj7 G7 Cmaj7 Bb7 Ebmaj7 C#7 F#maj7 E7 Amaj7 D7 Gmaj7"));
    cases.emplace_back("repeated harmony", parsedSlots("Dm7 Dm7 Dm7 Dm7 Dm7 Dm7 Dm7 Dm7"));
    cases.emplace_back("ambiguous tonal centre", parsedSlots("Cdim7 Ebdim7 Caug Eaug Csus2 Dsus4 Gdim7 Abaug"));

    auto halfBeats = parsedSlots("Cmaj7 C#dim7 Dm7 Eb7alt Em7 A7b9 Dm7 Db7");
    for (auto& slot : halfBeats)
        slot.lengthInBeats = 0.5f;
    cases.emplace_back("half-beat changes", halfBeats);

    for (int scale = 0; scale < arpe::kScaleTypeCount; ++scale)
    {
        auto overridden = parsedSlots("Cmaj7 Am7 Dm7 G7");
        for (auto& slot : overridden)
            slot.scale = static_cast<std::uint8_t>(scale);
        cases.emplace_back("scale override " + std::to_string(scale), overridden);
    }

    for (const auto& [name, slots] : cases)
    {
        const auto data = analysed(slots);
        for (int style = 0; style < arpe::kImprovStyleCount; ++style)
            for (std::uint64_t seed = kFirstGateSeed; seed < kFirstGateSeed + kGateSeeds; ++seed)
            {
                const auto request =
                    arpe::testing::qualityRequest(*data, static_cast<ImprovStyle>(style), seed, arpe::Meter{});
                const auto totals = measureCase(request, kMatrixBars);
                INFO(name << " style " << style << " seed " << seed);
                CHECK(totals.wrongNotes == 0);
                CHECK(totals.outOfRange == 0);
                CHECK(totals.notes > 0);
            }
    }
}

TEST_CASE("quality gates reject unmusical lines the generator did not write", "[improv][quality]")
{
    constexpr int kBars = 16;
    constexpr int kBeatsPerBar = 4;
    constexpr int kBeats = kBars * kBeatsPerBar;
    constexpr int kSixteenthsPerBeat = 4;
    constexpr double kSixteenth = 0.25;
    constexpr std::array<int, 7> kMajorScale{0, 2, 4, 5, 7, 9, 11};
    constexpr int kBaseNote = 60;

    const auto data = analysed(parsedSlots("Cmaj7 Am7 Dm7 G7"));
    const auto request = arpe::testing::qualityRequest(*data, ImprovStyle::Bebop, kFirstGateSeed, arpe::Meter{});
    const auto gates = loadGates();
    const std::vector<int> cadenceBars{4};
    const auto violations = [&](const LineBuilder& builder) {
        return violationsOf(arpe::testing::measureLine(builder.line, request, kBars, cadenceBars), gates.style, 0);
    };

    LineBuilder scaleRun;
    for (int step = 0; step < kBeats * kSixteenthsPerBeat; ++step)
    {
        const int degrees = static_cast<int>(kMajorScale.size());
        const int rising = step % (2 * degrees);
        scaleRun.add(step * kSixteenth, kSixteenth,
                     kBaseNote + 12 * (rising / degrees) + kMajorScale[static_cast<std::size_t>(rising % degrees)]);
    }
    const auto run = violations(scaleRun);
    CHECK(reports(run, "longest_run"));
    CHECK(reports(run, "onsets_per_bar"));
    CHECK(reports(run, "silence"));

    LineBuilder fragment;
    for (int bar = 0; bar < kBars; ++bar)
    {
        fragment.phrase = bar;
        for (int note = 0; note < kBeatsPerBar; ++note)
            fragment.add(bar * kBeatsPerBar + note * 0.5, 0.5, kBaseNote + 2 * note);
    }
    CHECK(reports(violations(fragment), "repeated_phrases"));

    LineBuilder cadence;
    for (int bar = 0; bar < kBars; ++bar)
    {
        cadence.phrase = bar;
        cadence.add(bar * kBeatsPerBar, 0.5, kBaseNote);
        cadence.add(bar * kBeatsPerBar + 3.0, 1.0, kBaseNote + 1);
    }
    const auto ignored = violations(cadence);
    CHECK(reports(ignored, "phrase_ending"));
    CHECK(reports(ignored, "cadence_ending"));
    CHECK(reports(ignored, "key_drift"));

    LineBuilder rests;
    rests.add(0.0, 1.0, kBaseNote);
    rests.add(kBeats / 2, 1.0, kBaseNote + 4);
    const auto silent = violations(rests);
    CHECK(reports(silent, "silence"));
    CHECK(reports(silent, "onsets_per_bar"));

    LineBuilder onePitch;
    for (int beat = 0; beat < kBeats; ++beat)
        onePitch.add(beat, 0.5, kBaseNote);
    const auto monotone = violations(onePitch);
    CHECK(reports(monotone, "top_pitch_class"));
    CHECK(reports(monotone, "register_span"));
    CHECK(reports(monotone, "rhythmic_entropy"));
}
