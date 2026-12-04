#include "Plugin/PerformanceEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

#include "Core/Performance/Arpeggiator.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordFunction.h"

namespace arpe
{
namespace
{
constexpr std::array<int, kPartCount> kPartChannels{3, 1, 2, 4, 5, 10};
constexpr std::array<int, kPartCount> kVoiceRoutingChannels{1, 9, 10, 11, 12, 13};
constexpr int kSingleChannel = 1;
constexpr int kFirstChannel = 1;
constexpr int kReleaseFirst = 0;
constexpr int kPlayAfterReleases = 1;
constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kSecondsPerMinute = 60.0;
constexpr float kHeldLengthUnknown = 0.0f;
}

int PerformanceEngine::channelFor(MidiRouting routing, PartId part, int voice) noexcept
{
    switch (routing)
    {
    case MidiRouting::ByPart:
        return kPartChannels[indexOf(part)];
    case MidiRouting::ByVoice:
        return part == PartId::Voices ? kFirstChannel + voice : kVoiceRoutingChannels[indexOf(part)];
    case MidiRouting::SingleChannel:
        break;
    }
    return kSingleChannel;
}

int PerformanceEngine::channelOf(const EngineSettings& settings, PartId part, int voice) noexcept
{
    const int forced = settings.parts[indexOf(part)].channel;
    return forced != kAutomaticChannel ? forced : channelFor(settings.routing, part, voice);
}
void PerformanceEngine::prepare(double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : sampleRate;
    clock.prepare(sampleRate);
    releaseRequested = true;
}

void PerformanceEngine::setProgression(const AnalyzedProgression& analyzed) noexcept
{
    progressionPlayer.setProgression(analyzed.progression);
    analysis = analyzed.analysis;
    releaseRequested = true;
}

void PerformanceEngine::setLiveChord(const Chord& chord) noexcept
{
    liveChord = chord;
    liveChordWaiting = true;
    liveKeys.push(chord);
}

void PerformanceEngine::requestRelease() noexcept
{
    releaseRequested = true;
}

std::size_t PerformanceEngine::heldVoiceCount() const noexcept
{
    return static_cast<std::size_t>(
        std::count_if(heldVoices.begin(), heldVoices.end(), [](const HeldVoice& voice) { return voice.active; }));
}

void PerformanceEngine::clearHeldVoices() noexcept
{
    for (auto& voice : heldVoices)
        voice = HeldVoice{};
}

void PerformanceEngine::releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept
{
    scheduler.releaseAll(sampleOffset, output);
    clearHeldVoices();
}

void PerformanceEngine::applySettings(const EngineSettings& settings) noexcept
{
    progressionPlayer.setBarBeats(settings.meter.beatsPerBar());
    progressionPlayer.setChordSource(settings.chordSource);
    progressionPlayer.setLiveQuantize(settings.liveQuantize);
    progressionPlayer.setVoicingSettings(settings.voicing);
    progressionPlayer.setPathSettings(settings.paths);
}

void PerformanceEngine::process(const EngineSettings& settings, const HostTransport& host, int numSamples,
                                std::size_t messageBudget, MidiNoteMessages& output) noexcept
{
    scheduler.setMessageBudget(messageBudget);
    settingsBpm = settings.bpm;

    const PartRouteSet newRoutes = routesOf(settings.parts);
    const bool routingChanged = settings.routing != routing || newRoutes != routes;
    if (hasRouting && routingChanged)
        releaseRequested = true;
    hasRouting = true;
    routing = settings.routing;
    routes = newRoutes;

    if (releaseRequested)
    {
        releaseAll(0, output);
        releaseRequested = false;
    }

    applySettings(settings);
    clockBlock = clock.advance(host, settings.hostSync, settings.bpm, settings.play, numSamples, settings.meter);

    const bool stopped = wasPlaying && !clockBlock.isPlaying;
    if (clockBlock.didJump || stopped)
    {
        releaseAll(0, output);
        improviser.reset();
    }
    wasPlaying = clockBlock.isPlaying;

    if (liveChordWaiting)
    {
        progressionPlayer.receiveLiveChord(liveChord, clockBlock.ppqStart);
        liveChordWaiting = false;
    }

    if (!clockBlock.isPlaying)
        return;

    for (int index = 0; index < clockBlock.segmentCount; ++index)
    {
        const auto& segment = clockBlock.segments[static_cast<std::size_t>(index)];
        if (index > 0)
            releaseAll(segment.sampleStart, output);
        processSegment(settings, segment, clockBlock.samplesPerQuarter, output);
    }
}

void PerformanceEngine::processSegment(const EngineSettings& settings, const ClockSegment& segment,
                                       double samplesPerQuarter, MidiNoteMessages& output) noexcept
{
    const BlockTiming timing{segment.ppqStart, segment.ppqEnd, samplesPerQuarter, segment.sampleStart,
                             segment.numSamples};
    double start = segment.ppqStart;

    while (start < segment.ppqEnd)
    {
        progressionPlayer.update(start);
        if (!progressionPlayer.hasChord())
        {
            releaseVoices(start, timing, output);
            break;
        }

        if (progressionPlayer.chordEnd() <= start)
            progressionPlayer.update(std::nextafter(start, kInfinity));

        double end = std::min(segment.ppqEnd, progressionPlayer.chordEnd());
        if (end <= start)
            end = segment.ppqEnd;

        generateRange(settings, start, end, timing, output);
        start = end;
    }

    scheduler.finishSegment(timing, output);
}

void PerformanceEngine::generateRange(const EngineSettings& settings, double start, double end,
                                      const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    actions.clear();

    if (isAudible(settings.parts, PartId::Voices))
        addVoiceActions(settings, start, end);
    else
        releaseVoices(start, timing, output);

    addArpeggioActions(settings, start, end);
    addImprovisationActions(settings, start, end);
    sortActions();
    performActions(timing, output);
}

PerformanceEngine::ChangeTimes PerformanceEngine::changeTimesOf(int voice, double start, double end) const noexcept
{
    ChangeTimes times;
    times.push_back(start);

    const double chordStart = progressionPlayer.position().chordStart;
    const auto index = static_cast<std::size_t>(voice);
    const auto addPoints = [&](const VoicePath& path, double origin) {
        for (const Waypoint& point : path.points)
        {
            const double time = origin + static_cast<double>(point.beat);
            if (time > start && time < end)
                times.push_back(time);
        }
    };

    addPoints(progressionPlayer.paths()[index], chordStart);
    if (progressionPlayer.carriesPreviousPaths())
        addPoints(progressionPlayer.carriedPaths()[index],
                  chordStart - static_cast<double>(progressionPlayer.carriedLength()));

    std::sort(times.begin(), times.end());
    return times;
}

void PerformanceEngine::addVoiceActions(const EngineSettings& settings, double start, double end) noexcept
{
    const double chordStart = progressionPlayer.position().chordStart;
    const auto voiceCount = static_cast<int>(progressionPlayer.soundingNotes(start - chordStart).size());

    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        HeldVoice expected = heldVoices[static_cast<std::size_t>(voice)];
        const auto voiceIndex = static_cast<std::uint8_t>(voice);

        if (voice >= voiceCount)
        {
            if (expected.active)
                actions.push_back({ActionKind::Release,
                                   {start, expected.note, 0, expected.channel, PartId::Voices, 0.0f, voiceIndex}});
            continue;
        }

        const auto channel = static_cast<std::uint8_t>(channelOf(settings, PartId::Voices, voice));
        const PartSettings& part = settings.parts[indexOf(PartId::Voices)];
        const auto velocity = static_cast<std::uint8_t>(scaledVelocity(part, kVoiceVelocity));
        for (const double time : changeTimesOf(voice, start, end))
        {
            const auto note = static_cast<std::uint8_t>(
                transposedNote(part, progressionPlayer.soundingNote(voice, time - chordStart)));
            if (expected.active && expected.note == note && expected.channel == channel)
                continue;

            if (expected.active)
                actions.push_back({ActionKind::Release,
                                   {time, expected.note, 0, expected.channel, PartId::Voices, 0.0f, voiceIndex}});
            actions.push_back(
                {ActionKind::Hold, {time, note, velocity, channel, PartId::Voices, 0.0f, voiceIndex}});
            expected = {true, channel, note};
        }
    }
}

void PerformanceEngine::addArpeggioActions(const EngineSettings& settings, double start, double end) noexcept
{
    const PartSettings& part = settings.parts[indexOf(PartId::Arp)];
    if (!part.enabled)
        return;

    const double chordStart = progressionPlayer.position().chordStart;
    const bool audible = isAudible(settings.parts, PartId::Arp);

    Arpeggiator::generate(
        settings.arp, start, end, [&](double ppq) { return progressionPlayer.soundingNotes(ppq - chordStart); },
        [&](const NoteEvent& event) {
            if (!audible)
                return;
            NoteEvent routed = event;
            routed.channel = static_cast<std::uint8_t>(channelOf(settings, PartId::Arp, event.voice));
            routed.note = static_cast<std::uint8_t>(transposedNote(part, event.note));
            routed.velocity = static_cast<std::uint8_t>(scaledVelocity(part, event.velocity));
            actions.push_back({ActionKind::Timed, routed});
        });
}

void PerformanceEngine::addImprovisationActions(const EngineSettings& settings, double start, double end) noexcept
{
    const PartSettings& part = settings.parts[indexOf(PartId::Improv)];
    if (!part.enabled)
        return;

    ImprovContext context{progressionPlayer.currentChord(), progressionPlayer.nextChord(),
                                progressionPlayer.chordEnd(), progressionPlayer.position().cycle,
                                progressionPlayer.cycleStart()};
    if (settings.chordSource == ChordSource::LiveMidi && !progressionPlayer.hasPendingChord())
    {
        const auto predicted = liveKeys.hasKey() ? ChordFunctionAnalyzer::predictNext(context.current, liveKeys.key())
                                                 : std::nullopt;
        context.nextKnown = predicted.has_value();
        if (predicted)
            context.next = *predicted;
    }
    const bool audible = isAudible(settings.parts, PartId::Improv);
    const auto channel = static_cast<std::uint8_t>(channelOf(settings, PartId::Improv, 0));
    ImprovSettings improvSettings = settings.improv;
    improvSettings.meter = clockBlock.meter;

    improviser.generate(
        improvSettings, start, end, [&](double) { return context; },
        [&](const NoteEvent& event) {
            if (!audible)
                return;
            NoteEvent routed = event;
            routed.channel = channel;
            routed.note = static_cast<std::uint8_t>(transposedNote(part, event.note));
            routed.velocity = static_cast<std::uint8_t>(scaledVelocity(part, event.velocity));
            actions.push_back({ActionKind::Timed, routed});
        });
}

void PerformanceEngine::sortActions() noexcept
{
    const auto rankOf = [](const Action& action) {
        return action.kind == ActionKind::Release ? kReleaseFirst : kPlayAfterReleases;
    };
    const auto isBefore = [&](const Action& a, const Action& b) {
        return a.event.ppq < b.event.ppq || (a.event.ppq == b.event.ppq && rankOf(a) < rankOf(b));
    };

    for (std::size_t index = 1; index < actions.size(); ++index)
    {
        for (std::size_t position = index; position > 0 && isBefore(actions[position], actions[position - 1]);
             --position)
            std::swap(actions[position], actions[position - 1]);
    }
}

void PerformanceEngine::performActions(const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    for (const Action& action : actions)
    {
        const NoteEvent& event = action.event;
        HeldVoice& held = heldVoices[static_cast<std::size_t>(event.voice) % heldVoices.size()];

        switch (action.kind)
        {
        case ActionKind::Timed:
            if (scheduler.playNote(event, timing, output))
                recordVisual(event);
            break;
        case ActionKind::Hold:
            held = {scheduler.holdNote(event, timing, output), event.channel, event.note};
            if (held.active)
                recordVisual(event);
            break;
        case ActionKind::Release:
            if (held.active && held.channel == event.channel && held.note == event.note)
            {
                scheduler.releaseHeldNote(event.ppq, event.channel, event.note, timing, output);
                held.active = false;
            }
            break;
        }
    }
}

void PerformanceEngine::releaseVoices(double ppq, const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    for (auto& held : heldVoices)
    {
        if (!held.active)
            continue;
        scheduler.releaseHeldNote(ppq, held.channel, held.note, timing, output);
        held.active = false;
    }
}
}

namespace arpe
{
void PerformanceEngine::recordVisual(const NoteEvent& event) noexcept
{
    const float length = event.source == PartId::Voices ? kHeldLengthUnknown : event.lengthBeats;
    visuals.push_back({event.ppq, length, event.note, event.velocity, static_cast<std::uint8_t>(event.source),
                       event.voice});
}

double PerformanceEngine::tempo() const noexcept
{
    if (clockBlock.samplesPerQuarter <= 0.0)
        return settingsBpm;
    return kSecondsPerMinute * sampleRate / clockBlock.samplesPerQuarter;
}

void PerformanceEngine::fillSnapshot(ChordVoiceSnapshot& snapshot, double ppq, std::uint32_t revision) const noexcept
{
    snapshot = ChordVoiceSnapshot{};
    snapshot.ppq = ppq;
    snapshot.beatsPerMinute = static_cast<float>(tempo());
    snapshot.beatsPerBar = static_cast<float>(clockBlock.meter.beatsPerBar());
    snapshot.progressionRevision = revision;
    snapshot.playing = clockBlock.isPlaying;

    if (!progressionPlayer.hasChord())
        return;

    const Chord& current = progressionPlayer.currentChord();
    const Chord& next = progressionPlayer.nextChord();
    const auto& position = progressionPlayer.position();
    const double beatInChord = ppq - position.chordStart;
    const auto sounding = progressionPlayer.soundingNotes(beatInChord);

    snapshot.beatInChord = beatInChord;
    snapshot.chordLength = progressionPlayer.currentLength();
    snapshot.chordIndex = static_cast<std::uint32_t>(position.chordIndex);
    snapshot.currentChordMask = pitchClassMask(current);
    snapshot.nextChordMask = pitchClassMask(next);
    snapshot.scaleMask = scaleMask(current);
    snapshot.currentRoot = current.root;
    snapshot.currentQuality = static_cast<std::uint8_t>(current.quality);
    snapshot.nextRoot = next.root;
    snapshot.nextQuality = static_cast<std::uint8_t>(next.quality);
    snapshot.voiceCount = static_cast<std::uint8_t>(sounding.size());

    for (std::size_t voice = 0; voice < sounding.size(); ++voice)
    {
        const VoicePath& path = progressionPlayer.paths()[voice];
        VoiceState& state = snapshot.voices[voice];
        state.currentNote = static_cast<std::uint8_t>(sounding[voice]);
        state.sourceNote = path.from;
        state.targetNote = path.to;
        state.resolvedStyle = static_cast<std::uint8_t>(path.resolvedStyle);
        state.waypointCount = static_cast<std::uint8_t>(path.points.size());
        for (std::size_t point = 0; point < path.points.size(); ++point)
            state.waypoints[point] = {path.points[point].beat, path.points[point].note, path.points[point].flags};
    }
}
}
