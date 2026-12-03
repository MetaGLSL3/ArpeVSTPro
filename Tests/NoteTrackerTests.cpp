#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Core/Constants.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Performance/NoteTracker.h"

namespace
{
constexpr arpe::BlockTiming kOneBeatBlock{0.0, 1.0, 1000.0, 0, 1000};

arpe::NoteEvent eventAt(double ppq, int note, float length, int channel = 1)
{
    return {ppq, static_cast<std::uint8_t>(note), 100, static_cast<std::uint8_t>(channel),
            arpe::NoteSource::Voices, length, 0};
}
}

TEST_CASE("retrigger emits note-off then note-on at the same offset", "[tracker]")
{
    arpe::NoteTracker tracker;
    arpe::MidiNoteMessages output;

    REQUIRE(tracker.noteOn(10, 3, 60, 90, arpe::NoteSource::Voices, output));
    REQUIRE(tracker.noteOn(25, 3, 60, 80, arpe::NoteSource::Arpeggio, output));

    REQUIRE(output.size() == 3);
    CHECK(output[1].sampleOffset == 25);
    CHECK_FALSE(output[1].isNoteOn);
    CHECK(output[2].sampleOffset == 25);
    CHECK(output[2].isNoteOn);
    CHECK(tracker.referenceCount(3, 60) == 2);

    tracker.noteOff(30, 3, 60, output);
    CHECK(output.size() == 3);
    tracker.noteOff(40, 3, 60, output);
    REQUIRE(output.size() == 4);
    CHECK_FALSE(output[3].isNoteOn);
    CHECK(output[3].sampleOffset == 40);
    CHECK(tracker.soundingNotes() == 0);

    tracker.noteOff(50, 3, 60, output);
    CHECK(output.size() == 4);
}

TEST_CASE("release all silences every channel", "[tracker]")
{
    arpe::NoteTracker tracker;
    arpe::MidiNoteMessages output;
    tracker.noteOn(0, 1, 60, 100, arpe::NoteSource::Voices, output);
    tracker.noteOn(0, 16, 127, 100, arpe::NoteSource::Improvisation, output);
    tracker.noteOn(0, 9, 0, 100, arpe::NoteSource::Arpeggio, output);
    output.clear();

    tracker.releaseAll(7, output);

    CHECK(output.size() == 3);
    for (const auto& message : output)
    {
        CHECK_FALSE(message.isNoteOn);
        CHECK(message.sampleOffset == 7);
    }
    CHECK(tracker.soundingNotes() == 0);
}

TEST_CASE("scheduler places note-offs in the block that contains them", "[scheduler]")
{
    auto scheduler = std::make_unique<arpe::EventScheduler>();
    arpe::MidiNoteMessages output;

    REQUIRE(scheduler->playNote(eventAt(0.25, 60, 1.5f), kOneBeatBlock, output));
    scheduler->finishSegment(kOneBeatBlock, output);
    REQUIRE(output.size() == 1);
    CHECK(output[0].sampleOffset == 250);
    CHECK(scheduler->pendingCount() == 1);

    output.clear();
    const arpe::BlockTiming nextBlock{1.0, 2.0, 1000.0, 0, 1000};
    scheduler->finishSegment(nextBlock, output);
    REQUIRE(output.size() == 1);
    CHECK_FALSE(output[0].isNoteOn);
    CHECK(output[0].sampleOffset == 750);
    CHECK(scheduler->pendingCount() == 0);
}

TEST_CASE("a due note-off is emitted before a note-on at the same time", "[scheduler]")
{
    auto scheduler = std::make_unique<arpe::EventScheduler>();
    arpe::MidiNoteMessages output;

    scheduler->playNote(eventAt(0.0, 60, 0.5f), kOneBeatBlock, output);
    scheduler->playNote(eventAt(0.5, 60, 0.25f), kOneBeatBlock, output);
    scheduler->finishSegment(kOneBeatBlock, output);

    REQUIRE(output.size() == 4);
    CHECK(output[0].isNoteOn);
    CHECK_FALSE(output[1].isNoteOn);
    CHECK(output[1].sampleOffset == 500);
    CHECK(output[2].isNoteOn);
    CHECK(output[2].sampleOffset == 500);
    CHECK_FALSE(output[3].isNoteOn);
    CHECK(output[3].sampleOffset == 750);
}

TEST_CASE("a full scheduler releases its oldest note first", "[scheduler]")
{
    auto scheduler = std::make_unique<arpe::EventScheduler>();
    arpe::MidiNoteMessages output;
    const arpe::BlockTiming longBlock{0.0, 1.0, 1000.0, 0, 1000};

    for (int index = 0; index < arpe::kMaxPendingEvents; ++index)
    {
        REQUIRE(scheduler->playNote(eventAt(0.0, index % 128, 100.0f, 1 + index / 128), longBlock, output));
        output.clear();
    }
    CHECK(scheduler->pendingCount() == static_cast<std::size_t>(arpe::kMaxPendingEvents));

    REQUIRE(scheduler->playNote(eventAt(0.5, 64, 100.0f, 8), longBlock, output));
    REQUIRE(output.size() == 2);
    CHECK_FALSE(output[0].isNoteOn);
    CHECK(output[0].channel == 1);
    CHECK(output[0].note == 0);
    CHECK(output[1].isNoteOn);
    CHECK(scheduler->pendingCount() == static_cast<std::size_t>(arpe::kMaxPendingEvents));

    output.clear();
    scheduler->releaseAll(0, output);
    CHECK(output.size() == static_cast<std::size_t>(arpe::kMaxPendingEvents));
    CHECK(scheduler->tracker().soundingNotes() == 0);
    CHECK(scheduler->pendingCount() == 0);
}
