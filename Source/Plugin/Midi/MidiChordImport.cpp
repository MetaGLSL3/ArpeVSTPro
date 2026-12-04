#include "Plugin/Midi/MidiChordImport.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "Core/Theory/ChordDetector.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kDefaultNumerator = 4;
constexpr int kDefaultDenominator = 4;
constexpr double kQuarterNotesPerWhole = 4.0;
constexpr double kHalf = 0.5;
constexpr double kMinimumOverlap = 0.25;
constexpr int kNoNote = 128;

struct HeldNote
{
    double start = 0.0;
    double end = 0.0;
    int note = 0;
};

double halfBarBeats(const juce::MidiFile& file)
{
    juce::MidiMessageSequence signatures;
    file.findAllTimeSigEvents(signatures);
    int numerator = kDefaultNumerator;
    int denominator = kDefaultDenominator;
    if (signatures.getNumEvents() > 0)
        signatures.getEventPointer(0)->message.getTimeSignatureInfo(numerator, denominator);
    return numerator * kQuarterNotesPerWhole / std::max(1, denominator) * kHalf;
}

std::vector<HeldNote> notesOf(const juce::MidiFile& file, double ticksPerQuarter)
{
    std::vector<HeldNote> notes;
    for (int track = 0; track < file.getNumTracks(); ++track)
    {
        juce::MidiMessageSequence sequence(*file.getTrack(track));
        sequence.updateMatchedPairs();
        for (int index = 0; index < sequence.getNumEvents(); ++index)
        {
            const auto& message = sequence.getEventPointer(index)->message;
            if (!message.isNoteOn() || message.getChannel() == MidiChordImport::kDrumChannel)
                continue;
            const double start = message.getTimeStamp() / ticksPerQuarter;
            const double end = sequence.getTimeOfMatchingKeyUp(index) / ticksPerQuarter;
            if (end > start)
                notes.push_back({start, end, message.getNoteNumber()});
        }
    }
    return notes;
}

std::optional<Chord> chordIn(const std::vector<HeldNote>& notes, double from, double to)
{
    unsigned mask = 0;
    int lowest = kNoNote;
    const double needed = (to - from) * kMinimumOverlap;
    for (const auto& note : notes)
    {
        const double overlap = std::min(note.end, to) - std::max(note.start, from);
        if (overlap < needed || overlap <= 0.0)
            continue;
        mask |= 1u << pitchClassOf(note.note);
        lowest = std::min(lowest, note.note);
    }
    if (lowest == kNoNote)
        return std::nullopt;
    return ChordDetector::detect(static_cast<std::uint16_t>(mask), lowest);
}
}

Progression MidiChordImport::detect(const juce::MidiFile& file)
{
    Progression progression{};
    const int ticksPerQuarter = file.getTimeFormat();
    if (ticksPerQuarter <= 0)
        return progression;

    const auto notes = notesOf(file, ticksPerQuarter);
    double last = 0.0;
    for (const auto& note : notes)
        last = std::max(last, note.end);

    const double window = halfBarBeats(file);
    const auto windows = static_cast<int>(std::ceil(last / window));
    const auto windowLength = static_cast<float>(window);
    for (int index = 0; index < windows; ++index)
    {
        const double from = index * window;
        const auto chord = chordIn(notes, from, from + window);
        auto& slots = progression.slots;
        if (slots.size() > 0 && (!chord || slots[slots.size() - 1].chord == *chord))
        {
            slots[slots.size() - 1].lengthInBeats += windowLength;
            continue;
        }
        if (chord && !slots.push_back(ChordSlot{*chord, windowLength}))
            break;
    }
    return progression;
}

Progression MidiChordImport::detect(const juce::File& file)
{
    juce::FileInputStream input(file);
    juce::MidiFile midi;
    if (!input.openedOk() || !midi.readFrom(input))
        return {};
    return detect(midi);
}
}
