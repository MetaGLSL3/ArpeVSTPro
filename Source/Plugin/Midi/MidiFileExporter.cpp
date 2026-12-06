#include "Plugin/Midi/MidiFileExporter.h"

#include <algorithm>
#include <cmath>

namespace arpe
{
namespace
{
constexpr double kMicrosecondsPerMinute = 60000000.0;
constexpr int kBankSelectMsb = 0;
constexpr int kBankSelectLsb = 32;
constexpr int kChannelVolume = 7;
constexpr int kPanController = 10;
constexpr int kPanCentre = 64;
constexpr int kHighestData = 127;
constexpr int kMidiFileType = 1;

juce::MidiMessage at(juce::MidiMessage message, double ticks)
{
    message.setTimeStamp(ticks);
    return message;
}

juce::MidiMessageSequence conductorTrack(const ExportScore& score)
{
    juce::MidiMessageSequence track;
    const auto microseconds = static_cast<int>(std::lround(kMicrosecondsPerMinute / score.bpm));
    track.addEvent(at(juce::MidiMessage::tempoMetaEvent(microseconds), 0.0));
    track.addEvent(at(juce::MidiMessage::timeSignatureMetaEvent(score.numerator, score.denominator), 0.0));
    static constexpr std::array<int, kPitchClasses> kKeySignatureSharps{
        0, 7, 2, -3, 4, -1, 6, 1, -1, 3, -2, 5};
    const int sharps = kKeySignatureSharps[static_cast<std::size_t>(score.key.root % kPitchClasses)];
    const bool minor = score.key.mode == SongMode::Minor || score.key.mode == SongMode::Dorian;
    track.addEvent(at(juce::MidiMessage::keySignatureMetaEvent(sharps, minor), 0.0));
    for (const auto& marker : score.markers)
        track.addEvent(at(juce::MidiMessage::textMetaEvent(MidiFileExporter::kMarkerMetaType, marker.name),
                          MidiFileExporter::ticksOf(marker.ppq, score.startPpq)));
    track.addEvent(at(juce::MidiMessage::endOfTrack(),
                      MidiFileExporter::ticksOf(score.endPpq, score.startPpq)));
    track.updateMatchedPairs();
    return track;
}

juce::MidiMessageSequence partTrack(const ExportScore& score, std::size_t index)
{
    const ExportPart& part = score.parts[index];
    juce::MidiMessageSequence track;
    track.addEvent(at(juce::MidiMessage::textMetaEvent(MidiFileExporter::kTrackNameMetaType, part.name), 0.0));
    if (part.program != kNoProgramChange)
    {
        track.addEvent(at(juce::MidiMessage::controllerEvent(part.channel, kBankSelectMsb, part.bankMsb), 0.0));
        track.addEvent(at(juce::MidiMessage::controllerEvent(part.channel, kBankSelectLsb, part.bankLsb), 0.0));
        track.addEvent(at(juce::MidiMessage::programChange(part.channel, part.program), 0.0));
    }
    track.addEvent(at(juce::MidiMessage::controllerEvent(part.channel, kChannelVolume, part.volume), 0.0));
    track.addEvent(at(juce::MidiMessage::controllerEvent(
                          part.channel, kPanController, std::clamp(part.pan + kPanCentre, 0, kHighestData)),
                      0.0));
    for (const PlayedNote& note : score.notes)
    {
        if (note.part != index)
            continue;
        const double ticks = MidiFileExporter::ticksOf(note.ppq, score.startPpq);
        if (note.on)
            track.addEvent(at(juce::MidiMessage::noteOn(note.channel, note.note, note.velocity), ticks));
        else
            track.addEvent(at(juce::MidiMessage::noteOff(note.channel, note.note), ticks));
    }
    track.addEvent(at(juce::MidiMessage::endOfTrack(),
                      MidiFileExporter::ticksOf(score.endPpq, score.startPpq)));
    track.updateMatchedPairs();
    return track;
}
}

double MidiFileExporter::ticksOf(double ppq, double startPpq) noexcept
{
    return std::round((ppq - startPpq) * kTicksPerQuarter);
}

juce::MidiFile MidiFileExporter::build(const ExportScore& score)
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote(kTicksPerQuarter);
    file.addTrack(conductorTrack(score));
    for (std::size_t index = 0; index < score.parts.size(); ++index)
        if (score.parts[index].enabled)
            file.addTrack(partTrack(score, index));
    return file;
}

bool MidiFileExporter::write(const ExportScore& score, const juce::File& file)
{
    const auto midi = build(score);
    file.deleteFile();
    juce::FileOutputStream stream(file);
    if (!stream.openedOk())
        return false;
    return midi.writeTo(stream, kMidiFileType);
}
}
