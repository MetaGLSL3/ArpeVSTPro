#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Core/Theory/ChordParser.h"
#include "Plugin/Midi/MidiChordImport.h"
#include "PluginRig.h"
#include "Ui/PluginEditor.h"
#include "Ui/ProgressionTools.h"

namespace
{
using arpetest::PluginRig;

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;
constexpr int kTicksPerQuarter = 960;
constexpr int kVelocity = 100;
constexpr int kChordChannel = 1;

void addNote(juce::MidiMessageSequence& track, int channel, int note, double startBeat, double endBeat)
{
    track.addEvent(juce::MidiMessage::noteOn(channel, note, static_cast<juce::uint8>(kVelocity)),
                   startBeat * kTicksPerQuarter);
    track.addEvent(juce::MidiMessage::noteOff(channel, note), endBeat * kTicksPerQuarter);
}

void addChord(juce::MidiMessageSequence& track, std::initializer_list<int> notes, double startBeat, double endBeat)
{
    for (const int note : notes)
        addNote(track, kChordChannel, note, startBeat, endBeat);
}

juce::MidiFile chordFile()
{
    juce::MidiMessageSequence meta;
    meta.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0.0);
    juce::MidiMessageSequence chords;
    addChord(chords, {50, 53, 57, 60}, 0.0, 2.0);
    addChord(chords, {50, 53, 57, 60}, 2.0, 4.0);
    addNote(chords, kChordChannel, 64, 1.0, 1.125);
    addChord(chords, {43, 47, 50, 53}, 4.0, 6.0);
    addChord(chords, {43, 47, 50, 53}, 6.0, 8.0);
    addChord(chords, {48, 52, 55, 59}, 8.0, 16.0);
    juce::MidiMessageSequence drums;
    for (int beat = 0; beat < 16; ++beat)
        addNote(drums, arpe::MidiChordImport::kDrumChannel, beat % 2 == 0 ? 36 : 38, beat, beat + 0.5);
    chords.updateMatchedPairs();
    drums.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote(kTicksPerQuarter);
    file.addTrack(meta);
    file.addTrack(chords);
    file.addTrack(drums);
    return file;
}

struct EditorHarness
{
    EditorHarness()
    {
        rig.set(arpetest::Ids::hostSync, 0.0f);
        editor.reset(rig.processor->createEditor());
        auto* main = dynamic_cast<arpe::PluginEditor*>(editor.get());
        REQUIRE(main != nullptr);
        progression = &main->progressionEditor();
    }

    bool apply(const juce::String& text)
    {
        progression->textField().setText(text);
        return progression->apply();
    }

    juce::String text() const { return rig.processor->progressionText(); }

    PluginRig rig{kBlock, kRate};
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    arpe::ProgressionEditor* progression = nullptr;
};
}

TEST_CASE("importing a generated MIDI file gives the expected chords", "[harmony][import]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto file = chordFile();
    const auto detected = arpe::MidiChordImport::detect(file);
    CHECK(arpe::ChordParser::formatProgression(detected) == "Dm7 G7 Cmaj7:8");

    const auto path = juce::File::createTempFile(".mid");
    {
        juce::FileOutputStream output(path);
        REQUIRE(output.openedOk());
        REQUIRE(file.writeTo(output));
    }
    CHECK(arpe::ChordParser::formatProgression(arpe::MidiChordImport::detect(path)) == "Dm7 G7 Cmaj7:8");

    EditorHarness harness;
    CHECK(harness.progression->importChords(arpe::MidiChordImport::detect(path)));
    CHECK(harness.text() == "Dm7 G7 Cmaj7:8");
    CHECK_FALSE(harness.progression->importChords(arpe::Progression{}));
    CHECK(harness.text() == "Dm7 G7 Cmaj7:8");
    path.deleteFile();
}

TEST_CASE("tile edits keep sections, repeats and the form", "[harmony][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorHarness harness;
    REQUIRE(harness.apply("[A] Dm7 G7 x2 [B] Cmaj7:8 ; A B A"));
    REQUIRE(harness.progression->tileCount() == 3);

    harness.progression->selectTile(0);
    harness.progression->changeSelectedLength(arpe::ProgressionEditor::kLengthStep);
    CHECK(harness.text() == "[A] Dm7:5 G7 x2 [B] Cmaj7:8 ; A B A");

    harness.progression->transpose(1);
    CHECK(harness.text() == "[A] Ebm7:5 Ab7 x2 [B] Dbmaj7:8 ; A B A");
    harness.progression->transpose(-1);
    CHECK(harness.text() == "[A] Dm7:5 G7 x2 [B] Cmaj7:8 ; A B A");

    harness.progression->setNumeralDisplay(true);
    CHECK(harness.text() == "[A] key=C ii7:5 V7 x2 [B] Imaj7:8 ; A B A");
    CHECK(harness.progression->numeralButton().getToggleState());
    CHECK(harness.progression->tile(1).getButtonText() == "V7");
    harness.progression->setNumeralDisplay(false);
    CHECK(harness.text() == "[A] key=C Dm7:5 G7 x2 [B] Cmaj7:8 ; A B A");
    CHECK_FALSE(harness.progression->numeralButton().getToggleState());

    harness.progression->selectTile(1);
    harness.progression->deleteSelected();
    CHECK(harness.text() == "[A] key=C Dm7:5 x2 [B] Cmaj7:8 ; A B A");
}

TEST_CASE("the form editor arranges sections and repeat counts", "[harmony][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorHarness harness;
    REQUIRE(harness.apply("[A] Dm7 G7 x2 [B] Em7 A7 Dm7 G7"));
    auto component = harness.progression->createFormEditor();
    auto* form = dynamic_cast<arpe::FormEditor*>(component.get());
    REQUIRE(form != nullptr);
    CHECK(form->formAllowed());
    REQUIRE(form->sectionTileCount() == 2);
    CHECK(form->formTileCount() == 0);
    REQUIRE(form->repeatControlCount() == 2);
    CHECK(form->repeatControl(0).getValue() == 2.0);

    for (const int section : {0, 0, 1, 0})
        form->sectionTile(section).onClick();
    CHECK(form->formTileCount() == 4);
    CHECK(harness.text() == "[A] Dm7 G7 x2 [B] Em7 A7 Dm7 G7 ; A A B A");

    form->formTile(1).onClick();
    CHECK(harness.text() == "[A] Dm7 G7 x2 [B] Em7 A7 Dm7 G7 ; A B A");

    form->repeatControl(1).setValue(3.0, juce::sendNotificationSync);
    CHECK(harness.text() == "[A] Dm7 G7 x2 [B] Em7 A7 Dm7 G7 x3 ; A B A");
    form->repeatControl(0).setValue(1.0, juce::sendNotificationSync);
    CHECK(harness.text() == "[A] Dm7 G7 [B] Em7 A7 Dm7 G7 x3 ; A B A");

    form->clearForm();
    CHECK(harness.text() == "[A] Dm7 G7 [B] Em7 A7 Dm7 G7 x3");

    REQUIRE(harness.apply("Am [A] C"));
    arpe::FormEditor intro{harness.progression->source(), nullptr};
    CHECK_FALSE(intro.formAllowed());
    CHECK_FALSE(intro.sectionTile(0).isEnabled());
}

TEST_CASE("the chord palette inserts diatonic chords of the analysed key", "[harmony][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorHarness harness;
    REQUIRE(harness.apply("Cm7 F7 Bbmaj7"));
    auto component = harness.progression->createChordPalette();
    auto* palette = dynamic_cast<arpe::ChordPalette*>(component.get());
    REQUIRE(palette != nullptr);
    CHECK(palette->keyName() == "Bb major");
    REQUIRE(palette->chordCount() == arpe::kDiatonicChordCount);
    CHECK(palette->chordButton(5).getButtonText() == "Gm7");

    palette->chordButton(5).onClick();
    CHECK(harness.text() == "Cm7 F7 Bbmaj7 Gm7");

    harness.progression->selectTile(0);
    palette->chordButton(4).onClick();
    CHECK(harness.text() == "Cm7 F7 F7 Bbmaj7 Gm7");
    CHECK(harness.progression->selectedTile() == 1);

    REQUIRE(harness.apply("key=Bb ii7 V7"));
    auto numeralComponent = harness.progression->createChordPalette();
    auto* numeralPalette = dynamic_cast<arpe::ChordPalette*>(numeralComponent.get());
    REQUIRE(numeralPalette != nullptr);
    CHECK(numeralPalette->chordButton(0).getButtonText() == "Imaj7");
    numeralPalette->chordButton(0).onClick();
    CHECK(harness.text() == "key=Bb ii7 V7 Imaj7");
}
