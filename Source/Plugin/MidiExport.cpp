#include "Plugin/MidiExport.h"

#include <map>
#include <memory>
#include <tuple>

#include "Core/Theory/ChordParser.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SongRenderer.h"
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

juce::String sectionMarkerName(SectionType type, int index)
{
    switch (type)
    {
    case SectionType::Intro:
        return "Intro";
    case SectionType::Verse:
        return "Verse " + juce::String(index);
    case SectionType::PreChorus:
        return "Pre-Chorus " + juce::String(index);
    case SectionType::Chorus:
        return "Chorus " + juce::String(index);
    case SectionType::Bridge:
        return "Bridge " + juce::String(index);
    case SectionType::Solo:
        return "Solo " + juce::String(index);
    case SectionType::Breakdown:
        return "Breakdown " + juce::String(index);
    case SectionType::Outro:
        return "Outro";
    }
    return {};
}

int channelFor(const EngineSettings& settings, PartId part, std::uint8_t voice)
{
    return PerformanceEngine::channelOf(settings, part, voice);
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
    score.key = settings.song.key;
    describeParts(score, settings);

    if (settings.song.on)
    {
        SongInputs inputs;
        inputs.settings = settings.song;
        inputs.bpm = settings.bpm;
        inputs.meter = settings.meter;
        inputs.progression = progressionText.toStdString();
        SongPlan plan;
        SongBuilder::build(inputs, plan);
        SongConductor::index(plan);
        score.endPpq = plan.meter.barStart(plan.totalBars);

        std::array<int, kSectionTypeCount> counts{};
        int firstBar = 0;
        for (const SongSection& section : plan.sections)
        {
            const int index = ++counts[static_cast<std::size_t>(section.type)];
            const double ppq = plan.meter.barStart(firstBar);
            score.markers.push_back({ppq, sectionMarkerName(section.type, index)});
            firstBar += section.bars;
        }

        SongRenderSettings renderSettings;
        renderSettings.voicing = settings.voicing;
        renderSettings.arp = settings.arp;
        renderSettings.bass = settings.bass;
        renderSettings.comp = settings.comp;
        renderSettings.drums = settings.drums;
        renderSettings.improv = settings.improv;
        renderSettings.enabled.fill(true);
        renderSettings.humanize = settings.improv.humanize;
        renderSettings.seed = settings.song.seed;
        SongRenderer renderer;
        renderer.prepare(plan, renderSettings);
        renderer.render(plan, renderSettings, 0.0, score.endPpq, [&](const SongEvent& event) {
            const int channel = channelFor(settings, event.part, event.voice);
            const double length = std::max(0.0, static_cast<double>(event.length));
            const double offPpq = std::min(score.endPpq, event.ppq + length);
            score.notes.push_back({event.ppq, static_cast<std::uint8_t>(indexOf(event.part)),
                                  static_cast<std::uint8_t>(channel),
                                  event.pitch, event.velocity, true});
            score.notes.push_back({offPpq, static_cast<std::uint8_t>(indexOf(event.part)),
                                   static_cast<std::uint8_t>(channel),
                                   event.pitch, 0, false});
        });
        closeHeldNotes(score.notes, score.endPpq);
        return score;
    }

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
    const bool songMode = offline->currentSettings().song.on;
    for (int block = 0; block < kMaximumRenderBlocks; ++block)
    {
        midi.clear();
        offline->processBlock(audio, midi);
        if (!songMode)
        {
            offline->captureFifo().drain([&score](const PlayedNote& note) {
                if (note.ppq < score.endPpq)
                    score.notes.push_back(note);
            });
        }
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
    for (const auto& marker : recorder.markers())
        score.markers.push_back({marker.first, marker.second});
    closeHeldNotes(score.notes, score.endPpq);
    return score;
}

juce::File MidiExport::temporaryFile(const juce::String& name)
{
    return juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name + kMidiExtension);
}
}
