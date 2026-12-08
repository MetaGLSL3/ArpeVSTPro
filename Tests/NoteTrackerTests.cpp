#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

#include "Core/Constants.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Performance/NoteStreamGuard.h"
#include "Core/Performance/NoteTracker.h"

namespace
{
constexpr arpe::BlockTiming kOneBeatBlock{0.0, 1.0, 1000.0, 0, 1000};

arpe::NoteEvent eventAt(double ppq, int note, float length, int channel = 1)
{
    return {ppq, static_cast<std::uint8_t>(note), 100, static_cast<std::uint8_t>(channel),
            arpe::PartId::Voices, length, 0};
}
}

TEST_CASE("retrigger emits note-off then note-on at the same offset", "[tracker]")
{
    arpe::NoteTracker tracker;
    arpe::MidiNoteMessages output;

    REQUIRE(tracker.noteOn(10, 3, 60, 90, arpe::PartId::Voices, output));
    REQUIRE(tracker.noteOn(25, 3, 60, 80, arpe::PartId::Arp, output));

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

TEST_CASE("the stream guard orders a block and keeps every note on and off paired", "[tracker][guard]")
{
    constexpr int kChannel = 1;
    constexpr int kNote = 72;
    auto guard = std::make_unique<arpe::NoteStreamGuard>();
    auto block = std::make_unique<arpe::MidiNoteMessages>();
    block->push_back({100, kChannel, kNote, 90, true, arpe::PartId::Arp});
    block->push_back({50, kChannel, kNote, 0, false, arpe::PartId::Improv});
    block->push_back({50, kChannel, kNote, 80, true, arpe::PartId::Improv});
    block->push_back({300, kChannel, kNote, 0, false, arpe::PartId::Improv});
    block->push_back({400, kChannel, kNote, 0, false, arpe::PartId::Arp});
    guard->apply(*block, 0);

    REQUIRE(block->size() == 4);
    const auto& messages = *block;
    CHECK((messages[0].sampleOffset == 50 && messages[0].isNoteOn));
    CHECK((messages[1].sampleOffset == 100 && !messages[1].isNoteOn));
    CHECK((messages[2].sampleOffset == 100 && messages[2].isNoteOn));
    CHECK((messages[3].sampleOffset == 300 && !messages[3].isNoteOn));
    CHECK_FALSE(guard->isSounding(kChannel, kNote));

    block->clear();
    block->push_back({10, kChannel, kNote, 0, false, arpe::PartId::Arp});
    guard->apply(*block, 0);
    CHECK(block->size() == 0);
}

TEST_CASE("the stream guard never emits a note of zero length", "[tracker][guard]")
{
    constexpr int kChannel = 3;
    constexpr int kNote = 65;
    auto guard = std::make_unique<arpe::NoteStreamGuard>();
    auto block = std::make_unique<arpe::MidiNoteMessages>();
    block->push_back({200, kChannel, kNote, 90, true, arpe::PartId::Voices});
    block->push_back({200, kChannel, kNote, 0, false, arpe::PartId::Voices});
    block->push_back({200, kChannel, kNote, 90, true, arpe::PartId::Voices});
    block->push_back({400, kChannel, kNote, 0, false, arpe::PartId::Voices});
    guard->apply(*block, 0);

    REQUIRE(block->size() == 2);
    CHECK(((*block)[0].isNoteOn && (*block)[0].sampleOffset == 200));
    CHECK((!(*block)[1].isNoteOn && (*block)[1].sampleOffset == 400));
    CHECK_FALSE(guard->isSounding(kChannel, kNote));

    block->clear();
    block->push_back({10, kChannel, kNote, 90, true, arpe::PartId::Voices});
    block->push_back({10, kChannel, kNote, 90, true, arpe::PartId::Arp});
    guard->apply(*block, 0);
    CHECK(block->size() == 1);
    CHECK(guard->isSounding(kChannel, kNote));
}

TEST_CASE("the stream guard leaves a consistent block untouched", "[tracker][guard]")
{
    auto guard = std::make_unique<arpe::NoteStreamGuard>();
    auto block = std::make_unique<arpe::MidiNoteMessages>();
    block->push_back({0, 2, 60, 0, false, arpe::PartId::Voices});
    block->push_back({10, 1, 60, 100, true, arpe::PartId::Voices});
    block->push_back({20, 1, 60, 0, false, arpe::PartId::Voices});
    block->push_back({20, 1, 60, 100, true, arpe::PartId::Voices});
    block->push_back({30, 1, 64, 100, true, arpe::PartId::Arp});
    guard->apply(*block, 1);

    REQUIRE(block->size() == 5);
    CHECK((*block)[0].channel == 2);
    CHECK((*block)[3].isNoteOn);
    CHECK(guard->isSounding(1, 60));
    CHECK(guard->isSounding(1, 64));
}

TEST_CASE("release all silences every channel", "[tracker]")
{
    arpe::NoteTracker tracker;
    arpe::MidiNoteMessages output;
    tracker.noteOn(0, 1, 60, 100, arpe::PartId::Voices, output);
    tracker.noteOn(0, 16, 127, 100, arpe::PartId::Improv, output);
    tracker.noteOn(0, 9, 0, 100, arpe::PartId::Arp, output);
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

TEST_CASE("the scheduler exports sounding band notes with their source and duration", "[scheduler][improv]")
{
    arpe::EventScheduler scheduler;
    arpe::MidiNoteMessages output;
    std::array<arpe::SoundingNote, 8> sounding{};

    const auto addTimed = [&](int note, int channel, arpe::PartId source) {
        auto event = eventAt(0.25, note, 1.0f, channel);
        event.source = source;
        REQUIRE(scheduler.playNote(event, kOneBeatBlock, output));
    };
    addTimed(60, 1, arpe::PartId::Arp);
    addTimed(64, 2, arpe::PartId::Bass);
    addTimed(67, 3, arpe::PartId::Comp);
    addTimed(70, 4, arpe::PartId::Drums);
    addTimed(72, 5, arpe::PartId::Improv);
    REQUIRE(scheduler.holdNote(eventAt(0.25, 55, 1.0f, 6), kOneBeatBlock, output));

    const std::size_t count = scheduler.copySoundingNotes(0.0, 2.0, sounding.data(), sounding.size());
    REQUIRE(count == 5);
    const auto hasSource = [&](int pitch, arpe::PartId source, double length) {
        return std::any_of(sounding.begin(), sounding.begin() + static_cast<std::ptrdiff_t>(count),
                           [=](const arpe::SoundingNote& note) {
                               return note.pitch == pitch && note.source == source &&
                                      std::abs(note.length - length) < 1.0e-9;
                           });
    };
    CHECK(hasSource(60, arpe::PartId::Arp, 1.0));
    CHECK(hasSource(64, arpe::PartId::Bass, 1.0));
    CHECK(hasSource(67, arpe::PartId::Comp, 1.0));
    CHECK(hasSource(70, arpe::PartId::Drums, 1.0));
    CHECK(hasSource(55, arpe::PartId::Voices, 1.75));
    CHECK_FALSE(hasSource(72, arpe::PartId::Improv, 1.0));
}

TEST_CASE("the scheduler sounding context can represent its full bounded capacity", "[scheduler][improv]")
{
    arpe::EventScheduler scheduler;
    arpe::MidiNoteMessages output;
    std::array<arpe::SoundingNote, arpe::kMaxPendingEvents + arpe::kMaxVoices> sounding{};

    for (int index = 0; index < arpe::kMaxPendingEvents; ++index)
    {
        const int channel = 9 + index / arpe::NoteTracker::kNotes;
        const int note = index % arpe::NoteTracker::kNotes;
        REQUIRE(scheduler.playNote(eventAt(0.25, note, 1.0f, channel), kOneBeatBlock, output));
    }
    for (int voice = 0; voice < arpe::kMaxVoices; ++voice)
    {
        auto event = eventAt(0.25, 127, 1.0f, voice + 1);
        REQUIRE(scheduler.holdNote(event, kOneBeatBlock, output));
    }

    const std::size_t count =
        scheduler.copySoundingNotes(0.0, 2.0, sounding.data(), sounding.size());
    CHECK(count == sounding.size());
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
