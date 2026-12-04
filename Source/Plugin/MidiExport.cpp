#include "Plugin/MidiExport.h"

#include <map>
#include <memory>
#include <tuple>

#include "Core/Theory/ChordParser.h"
#include "Plugin/PerformanceEngine.h"
#include "Plugin/PluginProcessor.h"

namespace arpe
{
namespace
{
constexpr std::array<const char*, kPartCount> kPartNames{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
constexpr int kStereoChannels = 2;
constexpr int kMaximumRenderBlocks = 1 << 20;
constexpr int kMinimumChoruses = 1;
constexpr int kMaximumChoruses = 16;
const juce::String kMidiExtension{".mid"};

void setValue(PluginProcessor& processor, const char* id, float value)
{
    if (auto* parameter = processor.parameters().getParameter(id))
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void closeHeldNotes(std::vector<PlayedNote>& notes, double endPpq)
{
    std::map<std::tuple<int, int, int>, PlayedNote> held;
    for (const PlayedNote& note : notes)
    {
        const auto key = std::make_tuple(static_cast<int>(note.part), static_cast<int>(note.channel),
                                         static_cast<int>(note.note));
        if (note.on)
            held[key] = note;
        else
            held.erase(key);
    }
    for (const auto& [key, note] : held)
    {
        PlayedNote release = note;
        release.ppq = endPpq;
        release.on = false;
        release.velocity = 0;
        notes.push_back(release);
    }
}

void describeParts(ExportScore& score, const EngineSettings& settings)
{
    for (std::size_t index = 0; index < score.parts.size(); ++index)
    {
        const PartSettings& part = settings.parts[index];
        ExportPart& target = score.parts[index];
        target.enabled = part.enabled;
        target.name = kPartNames[index];
        target.channel = PerformanceEngine::channelOf(settings, static_cast<PartId>(index), 0);
        target.program = part.program;
        target.bankMsb = part.bankMsb;
        target.bankLsb = part.bankLsb;
        target.volume = part.volume;
        target.pan = part.pan;
    }
}
}

double MidiExport::progressionBeats(const juce::String& progressionText)
{
    const auto parsed = ChordParser::parseProgression(progressionText.toStdString());
    double beats = 0.0;
    for (const ChordSlot& slot : parsed.progression.slots)
        beats += static_cast<double>(slot.lengthInBeats);
    return beats;
}

ExportScore MidiExport::scoreFor(const EngineSettings& settings, const juce::String& progressionText, int choruses)
{
    ExportScore score;
    score.bpm = settings.bpm;
    score.numerator = settings.meter.numerator();
    score.denominator = settings.meter.denominator();
    describeParts(score, settings);

    const auto parsed = ChordParser::parseProgression(progressionText.toStdString());
    const double beats = progressionBeats(progressionText);
    for (int chorus = 0; chorus < choruses; ++chorus)
    {
        double position = chorus * beats;
        for (const ChordSlot& slot : parsed.progression.slots)
        {
            score.markers.push_back({position, juce::String(ChordParser::formatChord(slot.chord))});
            position += static_cast<double>(slot.lengthInBeats);
        }
    }
    score.endPpq = choruses * beats;
    return score;
}

int MidiExport::chorusesOf(const EngineSettings&, const juce::AudioProcessorValueTreeState& state)
{
    const auto* value = state.getRawParameterValue(ParameterIds::exportChoruses);
    const int choruses = value != nullptr ? juce::roundToInt(value->load()) : kMinimumChoruses;
    return juce::jlimit(kMinimumChoruses, kMaximumChoruses, choruses);
}

ExportScore MidiExport::render(const juce::MemoryBlock& state, int choruses)
{
    auto offline = std::make_unique<PluginProcessor>();
    offline->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    setValue(*offline, ParameterIds::play, 1.0f);
    setValue(*offline, ParameterIds::hostSync, 0.0f);
    setValue(*offline, ParameterIds::synthOn, 0.0f);
    offline->prepareToPlay(kRenderSampleRate, kRenderBlockSize);

    ExportScore score = scoreFor(offline->currentSettings(), offline->progressionText(),
                                 juce::jlimit(kMinimumChoruses, kMaximumChoruses, choruses));
    juce::AudioBuffer<float> audio(kStereoChannels, kRenderBlockSize);
    juce::MidiBuffer midi;
    for (int block = 0; block < kMaximumRenderBlocks; ++block)
    {
        midi.clear();
        offline->processBlock(audio, midi);
        offline->captureFifo().drain([&score](const PlayedNote& note) {
            if (note.ppq < score.endPpq)
                score.notes.push_back(note);
        });
        if (offline->performanceEngine().lastBlock().ppqEnd >= score.endPpq)
            break;
    }
    closeHeldNotes(score.notes, score.endPpq);
    return score;
}

ExportScore MidiExport::capturedScore(const EngineSettings& settings, const CaptureRecorder& recorder)
{
    ExportScore score;
    score.bpm = settings.bpm;
    score.numerator = settings.meter.numerator();
    score.denominator = settings.meter.denominator();
    describeParts(score, settings);
    score.notes = recorder.notes();
    score.startPpq = std::max(0.0, recorder.windowStart(settings.meter.beatsPerBar()));
    score.endPpq = recorder.latest();
    closeHeldNotes(score.notes, score.endPpq);
    return score;
}

juce::File MidiExport::temporaryFile(const juce::String& name)
{
    return juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name + kMidiExtension);
}
}
