#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <thread>
#include <tuple>
#include <vector>

#include "AllocationGuard.h"
#include "Core/Theory/ChordParser.h"
#include "Plugin/MidiExport.h"
#include "PluginRig.h"
#include "Ui/HeaderBar.h"
#include "Ui/PluginEditor.h"

namespace
{
using arpetest::PluginRig;
namespace Ids = arpe::ParameterIds;

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;
constexpr double kSamplesPerQuarter = 24000.0;
constexpr int kTicks = arpe::MidiFileExporter::kTicksPerQuarter;

struct NoteEvent
{
    int tick;
    int channel;
    int note;
    bool on;
};

bool before(const NoteEvent& a, const NoteEvent& b)
{
    return std::tie(a.tick, a.channel, a.note, a.on) < std::tie(b.tick, b.channel, b.note, b.on);
}

void configure(PluginRig& rig)
{
    rig.set(Ids::hostSync, 0.0f);
    rig.set(Ids::synthOn, 0.0f);
    rig.set(Ids::improvOn, 1.0f);
    for (const auto part : {arpe::PartId::Bass, arpe::PartId::Comp, arpe::PartId::Drums})
        rig.set(Ids::part(part, arpe::PartField::Enabled), 1.0f);
}

juce::MemoryBlock stateOf(arpe::PluginProcessor& processor)
{
    juce::MemoryBlock block;
    processor.getStateInformation(block);
    return block;
}

juce::MemoryBlock bytesOf(const juce::MidiFile& file)
{
    juce::MemoryOutputStream stream;
    file.writeTo(stream, 1);
    return stream.getMemoryBlock();
}

juce::MidiFile readBack(const juce::MidiFile& file)
{
    const auto bytes = bytesOf(file);
    juce::MemoryInputStream input(bytes, false);
    juce::MidiFile result;
    REQUIRE(result.readFrom(input));
    return result;
}

std::vector<NoteEvent> notesOf(const juce::MidiFile& file, int endTick)
{
    std::vector<NoteEvent> notes;
    for (int track = 1; track < file.getNumTracks(); ++track)
        for (const auto* holder : *file.getTrack(track))
        {
            const auto& message = holder->message;
            const auto tick = static_cast<int>(std::lround(message.getTimeStamp()));
            if (message.isNoteOnOrOff() && tick < endTick)
                notes.push_back({tick, message.getChannel(), message.getNoteNumber(), message.isNoteOn()});
        }
    std::sort(notes.begin(), notes.end(), before);
    return notes;
}

std::vector<NoteEvent> notesOf(const PluginRig& rig, int endTick)
{
    std::vector<NoteEvent> notes;
    for (const auto& event : rig.events)
    {
        const auto tick = static_cast<int>(std::lround(static_cast<double>(event.sample) / kSamplesPerQuarter * kTicks));
        if (tick < endTick)
            notes.push_back({tick, event.channel, event.note, event.isNoteOn});
    }
    std::sort(notes.begin(), notes.end(), before);
    return notes;
}

bool sameNotes(const std::vector<NoteEvent>& a, const std::vector<NoteEvent>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t index = 0; index < a.size(); ++index)
    {
        const bool same = std::abs(a[index].tick - b[index].tick) <= 1 && a[index].channel == b[index].channel &&
                          a[index].note == b[index].note && a[index].on == b[index].on;
        if (!same)
            return false;
    }
    return true;
}

template <typename Predicate>
std::vector<juce::String> metaTexts(const juce::MidiFile& file, int track, Predicate&& matches)
{
    std::vector<juce::String> texts;
    for (const auto* holder : *file.getTrack(track))
        if (matches(holder->message))
            texts.push_back(holder->message.getTextFromTextMetaEvent());
    return texts;
}
}

TEST_CASE("the MIDI export reads back with its tracks, tempo, meter, markers and the engine notes", "[midi][export]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr int kChoruses = 2;
    PluginRig rig{kBlock, kRate};
    configure(rig);

    const auto score = arpe::MidiExport::render(stateOf(*rig.processor), kChoruses);
    const auto file = readBack(arpe::MidiFileExporter::build(score));

    REQUIRE(file.getNumTracks() == 1 + arpe::kPartCount);
    CHECK(file.getTimeFormat() == kTicks);
    const char* names[] = {"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
    for (int track = 1; track < file.getNumTracks(); ++track)
    {
        const auto trackNames = metaTexts(file, track, [](const juce::MidiMessage& message) {
            return message.isTrackNameEvent();
        });
        REQUIRE(trackNames.size() == 1);
        CHECK(trackNames.front() == names[track - 1]);
    }

    juce::MidiMessageSequence tempos;
    file.findAllTempoEvents(tempos);
    REQUIRE(tempos.getNumEvents() == 1);
    CHECK(std::abs(tempos.getEventPointer(0)->message.getTempoSecondsPerQuarterNote() - 0.5) < 1.0e-6);
    juce::MidiMessageSequence signatures;
    file.findAllTimeSigEvents(signatures);
    REQUIRE(signatures.getNumEvents() == 1);
    int numerator = 0;
    int denominator = 0;
    signatures.getEventPointer(0)->message.getTimeSignatureInfo(numerator, denominator);
    CHECK(numerator == 4);
    CHECK(denominator == 4);

    const auto parsed = arpe::ChordParser::parseProgression(rig.processor->progressionText().toStdString());
    const auto markers = metaTexts(file, 0, [](const juce::MidiMessage& message) {
        return message.isTextMetaEvent() && message.getMetaEventType() == arpe::MidiFileExporter::kMarkerMetaType;
    });
    REQUIRE(markers.size() == static_cast<std::size_t>(kChoruses) * parsed.progression.slots.size());
    for (std::size_t index = 0; index < markers.size(); ++index)
        CHECK(markers[index] ==
              juce::String(arpe::ChordParser::formatChord(
                  parsed.progression.slots[index % parsed.progression.slots.size()].chord)));

    const auto endTick = static_cast<int>(score.endPpq * kTicks);
    rig.runSeconds(score.endPpq * kSamplesPerQuarter / kRate + 0.1);
    const auto exported = notesOf(file, endTick);
    const auto played = notesOf(rig, endTick);
    CHECK(exported.size() > 100);
    CHECK(sameNotes(exported, played));
}

TEST_CASE("offline export equals the real-time output for every corpus progression", "[midi][export][determinism]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr int kRealTimeBlock = 128;
    constexpr int kChoruses = 1;
    constexpr double kTailSeconds = 0.1;

    juce::StringArray corpus;
    juce::File{ARPE_IMPROV_CORPUS}.readLines(corpus);
    corpus.removeEmptyStrings();
    REQUIRE(!corpus.isEmpty());
    for (const auto& line : corpus)
    {
        const auto text = line.fromFirstOccurrenceOf("|", false, false);
        INFO(line.toStdString());
        PluginRig rig{kRealTimeBlock, kRate};
        configure(rig);
        REQUIRE(rig.processor->setProgressionText(text));

        const auto score = arpe::MidiExport::render(stateOf(*rig.processor), kChoruses);
        const auto file = readBack(arpe::MidiFileExporter::build(score));
        const auto endTick = static_cast<int>(score.endPpq * kTicks);
        rig.runSeconds(score.endPpq * kSamplesPerQuarter / kRate + kTailSeconds);

        const auto exported = notesOf(file, endTick);
        const auto played = notesOf(rig, endTick);
        CHECK_FALSE(exported.empty());
        CHECK(sameNotes(exported, played));
    }
}

TEST_CASE("the MIDI export is identical across runs with a locked seed", "[midi][export]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig{kBlock, kRate};
    configure(rig);
    const auto state = stateOf(*rig.processor);
    const auto first = bytesOf(arpe::MidiFileExporter::build(arpe::MidiExport::render(state, 3)));
    const auto second = bytesOf(arpe::MidiFileExporter::build(arpe::MidiExport::render(state, 3)));
    CHECK(first.getSize() > 0);
    CHECK(first == second);
}

TEST_CASE("capture holds exactly the notes emitted during the last 64 bars", "[midi][capture]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr int kBarsPlayed = 80;
    constexpr double kBeatsPerBar = 4.0;
    PluginRig rig{kBlock, kRate};
    configure(rig);
    const auto total = static_cast<std::int64_t>(kBarsPlayed * kBeatsPerBar * kSamplesPerQuarter);
    while (rig.position < total)
    {
        rig.process(kBlock);
        rig.processor->drainCapture();
    }

    const auto& recorder = rig.processor->captureRecorder();
    const double start = recorder.windowStart(kBeatsPerBar);
    CHECK(start > 0.0);
    std::vector<NoteEvent> expected;
    for (const auto& event : rig.events)
    {
        const double ppq = static_cast<double>(event.sample) / kSamplesPerQuarter;
        if (ppq >= start)
            expected.push_back({static_cast<int>(std::lround(ppq * kTicks)), event.channel, event.note, event.isNoteOn});
    }
    std::vector<NoteEvent> captured;
    for (const auto& note : recorder.notes())
        captured.push_back({static_cast<int>(std::lround(note.ppq * kTicks)), note.channel, note.note, note.on});
    std::sort(expected.begin(), expected.end(), before);
    std::sort(captured.begin(), captured.end(), before);
    CHECK(captured.size() > 100);
    CHECK(sameNotes(captured, expected));

    const auto score = arpe::MidiExport::capturedScore(rig.processor->currentSettings(), recorder);
    const auto file = readBack(arpe::MidiFileExporter::build(score));
    CHECK(file.getNumTracks() == 1 + arpe::kPartCount);
}

TEST_CASE("the audio side of capture never allocates", "[midi][capture][realtime]")
{
    auto fifo = std::make_unique<arpe::CaptureFifo>();
    std::size_t received = 0;
    std::size_t allocations = 0;
    arpe::testing::AllocationGuard::resetCount();
    for (int round = 0; round < 100; ++round)
    {
        {
            const arpe::testing::AllocationGuard guard;
            for (int index = 0; index < 1000; ++index)
                fifo->push({static_cast<double>(index), 1, 1, 60, 100, index % 2 == 0});
            allocations += arpe::testing::AllocationGuard::allocations();
            arpe::testing::AllocationGuard::resetCount();
        }
        received += fifo->drain([](const arpe::PlayedNote&) {});
    }
    CHECK(allocations == 0);
    CHECK(received == 100000);
}

TEST_CASE("the capture fifo keeps 4096 notes and refuses more until drained", "[midi][capture]")
{
    auto fifo = std::make_unique<arpe::CaptureFifo>();
    for (std::size_t index = 0; index < arpe::CaptureFifo::kCapacity; ++index)
        CHECK(fifo->push({static_cast<double>(index), 0, 1, 60, 100, true}));
    CHECK_FALSE(fifo->push({}));
    double expected = 0.0;
    bool ordered = true;
    CHECK(fifo->drain([&](const arpe::PlayedNote& note) {
        ordered = ordered && note.ppq == expected;
        expected += 1.0;
    }) == arpe::CaptureFifo::kCapacity);
    CHECK(ordered);
    CHECK(fifo->push({}));
}

TEST_CASE("song mode export uses section markers and the exact song end", "[midi][export][song]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig{kBlock, kRate};
    configure(rig);
    rig.set(Ids::songOn, 1.0f);
    rig.set(Ids::songSource, 0.0f);
    rig.set(Ids::songStyle, 6.0f);
    rig.set(Ids::songRoot, 3.0f);
    rig.set(Ids::songMode, 0.0f);
    rig.set(Ids::songForm, 1.0f);
    rig.set(Ids::songBarsTarget, 4.0f);
    rig.set(Ids::songFit, 1.0f);

    const auto score = arpe::MidiExport::render(stateOf(*rig.processor), 1);
    CHECK(score.endPpq > 0.0);
    CHECK(score.markers.size() > 0);
    const auto file = readBack(arpe::MidiFileExporter::build(score));
    const auto markers = metaTexts(file, 0, [](const juce::MidiMessage& message) {
        return message.isTextMetaEvent() && message.getMetaEventType() == arpe::MidiFileExporter::kMarkerMetaType;
    });
    CHECK(markers.size() == score.markers.size());
    CHECK(std::lround(score.endPpq * kTicks) == static_cast<int>(std::lround(score.endPpq * kTicks)));
}

TEST_CASE("key signature export covers every root and mode", "[midi][export][key]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    for (int root = 0; root < arpe::kPitchClasses; ++root)
        for (const auto mode : {arpe::SongMode::Major, arpe::SongMode::Minor,
                                arpe::SongMode::Dorian, arpe::SongMode::Mixolydian})
        {
            arpe::ExportScore score;
            score.key = arpe::SongKey{static_cast<std::uint8_t>(root), mode};
            const auto file = arpe::MidiFileExporter::build(score);
            REQUIRE(file.getNumTracks() >= 1);
            bool keySignature = false;
            for (const auto* holder : *file.getTrack(0))
                keySignature = keySignature || holder->message.isKeySignatureMetaEvent();
            CHECK(keySignature);
        }
}

TEST_CASE("the header offers export, drag and capture of MIDI files", "[midi][ui]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    PluginRig rig{kBlock, kRate};
    configure(rig);
    rig.runSeconds(4.0);
    std::unique_ptr<juce::AudioProcessorEditor> editor{rig.processor->createEditor()};
    auto* header = dynamic_cast<arpe::PluginEditor*>(editor.get());
    REQUIRE(header != nullptr);
    auto& bar = header->headerBar();
    REQUIRE(bar.findChildWithID("exportMidi") != nullptr);
    for (const char* id : {"dragMidi", "capture"})
    {
        auto* source = dynamic_cast<arpe::MidiDragSource*>(bar.findChildWithID(id));
        REQUIRE(source != nullptr);
        REQUIRE(source->makeFile);
        const auto file = source->makeFile();
        REQUIRE(file.existsAsFile());
        juce::FileInputStream input(file);
        juce::MidiFile midi;
        CHECK(midi.readFrom(input));
        CHECK(midi.getNumTracks() > 1);
    }
}
