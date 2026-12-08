#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <vector>

#include "FactoryPresets.h"
#include "PluginRig.h"
#include "QualityHarness.h"
#include "Core/Improv/HarmonicContext.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongConductor.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Plugin/MidiExport.h"

namespace
{
using arpe::testing::Gate;

constexpr int kAuditBars = 64;
constexpr int kMinimumImprovPresets = 90;
constexpr double kCaseStrongChordTones = 0.80;
constexpr double kCasePhraseEndings = 0.60;
constexpr double kCaseMotifRecurrence = 0.10;
constexpr double kCaseKeyDrift = 0.15;
constexpr double kCaseTopPitchClass = 0.45;
constexpr double kCaseMinimumSilence = 0.10;
constexpr double kCaseMaximumSilence = 0.75;
constexpr double kCaseMinimumOnsets = 1.0;
constexpr double kCaseMaximumOnsets = 15.0;

std::unique_ptr<arpe::AnalyzedProgression> analysed(const juce::String& text)
{
    const auto parsed = arpe::ChordParser::parseProgression(text.toStdString());
    REQUIRE_FALSE(parsed.error.has_value());
    auto data = std::make_unique<arpe::AnalyzedProgression>();
    data->progression = parsed.progression;
    data->progression.revision = 1;
    data->analysis = arpe::KeyAnalyzer::analyze(data->progression);
    return data;
}

void auditProgressionPreset(const arpe::EngineSettings& engine, const arpe::AnalyzedProgression& source)
{
    arpe::PhraseRequest request;
    request.source = &source;
    request.settings = engine.improv;
    request.settings.meter = engine.meter;
    request.style = arpe::styleProfile(engine.improv.style);
    const auto totals =
        arpe::testing::measureLine(arpe::testing::renderLine(request, kAuditBars), request, kAuditBars);

    INFO("style " << static_cast<int>(engine.improv.style) << " seed " << engine.improv.seed << ' ' << totals.trace);
    CHECK(totals.notes > 0);
    CHECK(totals.wrongNotes == 0);
    CHECK(totals.outOfRange == 0);
    CHECK(totals.value(Gate::StableStrong) >= kCaseStrongChordTones);
    CHECK(totals.value(Gate::ChordToneStrong) >= kCaseStrongChordTones);
    CHECK(totals.value(Gate::PhraseEnding) >= kCasePhraseEndings);
    CHECK(totals.value(Gate::MotifRecurrence) >= kCaseMotifRecurrence);
    CHECK(totals.value(Gate::KeyDrift) <= kCaseKeyDrift);
    CHECK(totals.value(Gate::TopPitchClass) <= kCaseTopPitchClass);
    CHECK(totals.value(Gate::Silence) >= kCaseMinimumSilence);
    CHECK(totals.value(Gate::Silence) <= kCaseMaximumSilence);
    CHECK(totals.value(Gate::OnsetsPerBar) >= kCaseMinimumOnsets);
    CHECK(totals.value(Gate::OnsetsPerBar) <= kCaseMaximumOnsets);
}

void auditSongPreset(const arpe::EngineSettings& engine, const juce::String& progressionText,
                     const arpe::AnalyzedProgression& source)
{
    arpe::SongInputs inputs;
    inputs.settings = engine.song;
    inputs.bpm = engine.bpm;
    inputs.meter = engine.meter;
    inputs.progression = progressionText.toStdString();
    auto plan = std::make_unique<arpe::SongPlan>();
    arpe::SongBuilder::build(inputs, *plan);
    arpe::SongConductor::index(*plan);

    std::vector<arpe::PlannedNote> notes;
    const auto score = arpe::MidiExport::scoreFor(engine, progressionText, 1);
    for (const auto& note : score.notes)
        if (note.on && note.part == arpe::indexOf(arpe::PartId::Improv))
            notes.push_back({note.ppq, 0.0f, note.note});
    REQUIRE_FALSE(notes.empty());

    arpe::SafetyContext context;
    context.source = &source;
    context.songPlan = plan.get();
    context.style = engine.improv.style;
    context.meter = plan->meter;
    int unsafe = 0;
    int outOfRange = 0;
    for (const auto& note : notes)
    {
        const auto masks = context.masksAt(note.ppq);
        unsafe += (masks.allowed >> (note.note % arpe::testing::kPitchClasses) & 1u) != 0 ? 0 : 1;
        outOfRange += note.note < engine.improv.low || note.note > engine.improv.high ? 1 : 0;
    }
    INFO("song style " << static_cast<int>(engine.song.style) << " seed " << engine.song.seed << " notes "
                       << notes.size());
    CHECK(unsafe == 0);
    CHECK(outOfRange == 0);
}
}

TEST_CASE("every factory preset with the improviser passes the quality audit", "[improv][presets][quality]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    int audited = 0;
    for (const auto& file : arpetest::factoryPresetFiles())
    {
        arpetest::PluginRig rig;
        REQUIRE(rig.processor->loadPreset(file));
        const auto engine = rig.processor->currentSettings();
        const bool improvises = engine.parts[arpe::indexOf(arpe::PartId::Improv)].enabled;
        if (!improvises)
            continue;
        ++audited;
        INFO(file.getFileName());
        CHECK(engine.improv.safety == arpe::ImprovSafety::Strict);
        const auto text = rig.processor->progressionText();
        const auto source = analysed(text);
        if (engine.song.on)
            auditSongPreset(engine, text, *source);
        else
            auditProgressionPreset(engine, *source);
    }
    CHECK(audited >= kMinimumImprovPresets);
}
