#include "Plugin/PerformanceEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

#include "Core/Band/BassEngine.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Performance/Arpeggiator.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SectionProfile.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordFunction.h"

namespace arpe
{
namespace
{
constexpr std::array<int, kPartCount> kPartChannels{3, 1, 2, 4, 5, 10};
constexpr std::array<int, kPartCount> kVoiceRoutingChannels{1, 9, 10, 4, 5, 10};
constexpr int kSingleChannel = 1;
constexpr int kFirstChannel = 1;
constexpr int kReleaseFirst = 0;
constexpr int kPlayAfterReleases = 1;
constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kSecondsPerMinute = 60.0;
constexpr float kHeldLengthUnknown = 0.0f;
constexpr double kEnsembleLookBackBeats = 1.0;
}

int PerformanceEngine::channelFor(MidiRouting routing, PartId part, int voice) noexcept
{
    if (part == PartId::Drums)
        return kPartChannels[indexOf(PartId::Drums)];
    switch (routing)
    {
    case MidiRouting::ByPart:
        return kPartChannels[indexOf(part)];
    case MidiRouting::ByVoice:
        return part == PartId::Voices ? kFirstChannel + voice : kVoiceRoutingChannels[indexOf(part)];
    case MidiRouting::SingleChannel:
    case MidiRouting::Custom:
        break;
    }
    return kSingleChannel;
}

int PerformanceEngine::channelOf(const EngineSettings& settings, PartId part, int voice) noexcept
{
    if (settings.routing == MidiRouting::Custom)
        return settings.parts[indexOf(part)].channel;
    return channelFor(settings.routing, part, voice);
}
PartPrograms PerformanceEngine::programsOf(const EngineSettings& settings) noexcept
{
    PartPrograms result{};
    for (int index = 0; index < kPartCount; ++index)
    {
        const auto part = static_cast<PartId>(index);
        const PartSettings& source = settings.parts[indexOf(part)];
        PartProgram& program = result[indexOf(part)];
        program.active = source.enabled;
        program.program = source.program;
        program.bankMsb = source.bankMsb;
        program.bankLsb = source.bankLsb;
        program.volume = source.volume;
        program.pan = source.pan;
        const bool perVoice = part == PartId::Voices && settings.routing == MidiRouting::ByVoice;
        const int channelCount = perVoice ? std::clamp(settings.voicing.voiceCount, 1, kMaxVoices) : 1;
        for (int voice = 0; voice < channelCount; ++voice)
            program.channels.push_back(channelOf(settings, part, voice));
    }
    return result;
}

void PerformanceEngine::prepare(double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : sampleRate;
    clock.prepare(sampleRate);
    releaseRequested = true;
}

void PerformanceEngine::setSongPlan(const SongPlan* plan, const SongRenderSettings& settings) noexcept
{
    if (plan == nullptr)
    {
        pendingSongMode = false;
        return;
    }
    pendingSongPlan = plan;
    songRenderSettings = settings;
    pendingSongMode = true;
    if (!activeSongMode || !activeSongPlan)
        applyPendingSongPlan();
}

void PerformanceEngine::clearSongPlan() noexcept
{
    pendingSongMode = false;
    activeSongMode = false;
    activeSongBar = -1;
    activeSongPlan = nullptr;
    pendingSongPlan = nullptr;
    improv.setSongPlan(nullptr);
}

void PerformanceEngine::applyPendingSongPlan() noexcept
{
    if (!pendingSongMode)
        return;
    activeSongPlan = pendingSongPlan;
    activeSongMode = true;
    pendingSongMode = false;
    activeSongBar = -1;
    improv.setSongPlan(activeSongPlan);
}

BarContext PerformanceEngine::barContext(int bar) const noexcept
{
    if (!activeSongMode)
        return SongConductor::neutral(bar);
    return SongConductor::contextFor(*activeSongPlan, bar);
}

void PerformanceEngine::setProgression(const AnalyzedProgression& analyzed) noexcept
{
    progressionPlayer.setProgression(analyzed.progression);
    improv.setProgression(analyzed);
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
    const std::size_t first = output.size();
    releaseNotes(sampleOffset, output);
    stream.apply(output, first);
}

void PerformanceEngine::releaseNotes(int sampleOffset, MidiNoteMessages& output) noexcept
{
    scheduler.releaseAll(sampleOffset, output);
    clearHeldVoices();
    restartImprovisation();
}

void PerformanceEngine::restartImprovisation() noexcept
{
    improv.reset();
    anchored = false;
}

void PerformanceEngine::setLeadInput(const LeadEvent* events, int count) noexcept
{
    leadInput.clear();
    for (int index = 0; index < count; ++index)
        if (!leadInput.push_back(events[index]))
            break;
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
    const std::size_t first = output.size();
    processNotes(settings, host, numSamples, messageBudget, output);
    stream.apply(output, first);
}

void PerformanceEngine::processNotes(const EngineSettings& settings, const HostTransport& host, int numSamples,
                                     std::size_t messageBudget, MidiNoteMessages& output) noexcept
{
    scheduler.setMessageBudget(messageBudget);
    controls.clear();
    programs.clear();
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
        releaseNotes(0, output);
        releaseRequested = false;
    }

    applySettings(settings);
    clockBlock = clock.advance(host, settings.hostSync, settings.bpm, settings.play, numSamples, settings.meter);

    if (clockBlock.isPlaying && !wasPlaying)
        programSender.requestResend();
    programSender.send(programsOf(settings), programs);

    const bool stopped = wasPlaying && !clockBlock.isPlaying;
    if (clockBlock.didJump || stopped)
    {
        releaseNotes(0, output);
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
            releaseNotes(segment.sampleStart, output);
        processSegment(settings, segment, clockBlock.samplesPerQuarter, output);
        renderImprovisation(settings, segment, clockBlock.samplesPerQuarter, output);
    }
}

void PerformanceEngine::processSegment(const EngineSettings& settings, const ClockSegment& segment,
                                       double samplesPerQuarter, MidiNoteMessages& output) noexcept
{
    const BlockTiming timing{segment.ppqStart, segment.ppqEnd, samplesPerQuarter, segment.sampleStart,
                             segment.numSamples};
    if (activeSongMode || pendingSongMode)
    {
        generateSongRange(settings, segment.ppqStart, segment.ppqEnd, timing, output);
        captureSoundingNotes(settings, segment);
        scheduler.finishSegment(timing, output);
        return;
    }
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

    captureSoundingNotes(settings, segment);
    scheduler.finishSegment(timing, output);
}

void PerformanceEngine::captureSoundingNotes(const EngineSettings& settings, const ClockSegment& segment) noexcept
{
    const double earliest = segment.ppqStart - kEnsembleLookBackBeats;
    scheduler.forgetSoundingBefore(earliest);
    soundingNoteCount = 0;
    if (!settings.parts[indexOf(PartId::Improv)].enabled || settings.improv.safety == ImprovSafety::Free)
        return;
    soundingNoteCount = scheduler.copySoundingNotes(earliest, std::numeric_limits<double>::max(), soundingNotes.data(),
                                                    soundingNotes.size());
}

void PerformanceEngine::generateRange(const EngineSettings& settings, double start, double end,
                                      const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    if (activeSongMode || pendingSongMode)
    {
        generateSongRange(settings, start, end, timing, output);
        return;
    }
    actions.clear();

    if (isAudible(settings.parts, PartId::Voices))
        addVoiceActions(settings, start, end);
    else
        releaseVoices(start, timing, output);

    addArpeggioActions(settings, start, end);
    addBassActions(settings, start, end);
    addCompActions(settings, start, end);
    addDrumActions(settings, start, end);
    sortActions();
    performActions(timing, output);
}

void PerformanceEngine::generateSongRange(const EngineSettings& settings, double start, double end,
                                          const BlockTiming& timing, MidiNoteMessages& output) noexcept
{
    if (!activeSongMode)
        applyPendingSongPlan();
    if (!activeSongMode)
        return;

    if (pendingSongMode)
    {
        const int bar = static_cast<int>(activeSongPlan->meter.barIndex(start));
        if (bar >= activeSongBar + 1)
        {
            releaseNotes(timing.sampleStart, output);
            applyPendingSongPlan();
            activeSongBar = bar;
        }
    }
    if (activeSongBar < 0)
        activeSongBar = static_cast<int>(activeSongPlan->meter.barIndex(start));

    actions.clear();
    songRenderer.render(*activeSongPlan, songRenderSettings, start, end, [&](const SongEvent& event) {
        const PartSettings& part = settings.parts[indexOf(event.part)];
        if (!part.enabled || !isAudible(settings.parts, event.part))
            return;
        const int channel = channelOf(settings, event.part, event.voice);
        const int pitch = transposedNote(part, event.pitch);
        const int velocity = scaledVelocity(part, event.velocity);
        actions.push_back({ActionKind::Timed,
                          {event.ppq, static_cast<std::uint8_t>(pitch), static_cast<std::uint8_t>(velocity),
                           static_cast<std::uint8_t>(channel), event.part, event.length,
                           static_cast<std::uint8_t>(event.voice)}});
        actions.push_back({ActionKind::Release,
                          {event.ppq + static_cast<double>(event.length),
                           static_cast<std::uint8_t>(pitch), 0, static_cast<std::uint8_t>(channel), event.part, 0.0f,
                           static_cast<std::uint8_t>(event.voice)}});
    });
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

void PerformanceEngine::addBassActions(const EngineSettings& settings, double start, double end) noexcept
{
    const PartSettings& part = settings.parts[indexOf(PartId::Bass)];
    if (!part.enabled || !isAudible(settings.parts, PartId::Bass))
        return;
    syncLiveChord(settings);
    const AnalyzedProgression* source = improv.source();
    if (source == nullptr)
        return;

    BassSettings bass = settings.bass;
    bass.meter = clockBlock.meter;
    const auto channel = static_cast<std::uint8_t>(channelOf(settings, PartId::Bass, 0));
    BassEngine::generate(bass, *source, start, end, [&](const BassNote& note) {
        const NoteEvent event{note.ppq,
                              static_cast<std::uint8_t>(transposedNote(part, note.pitch)),
                              static_cast<std::uint8_t>(scaledVelocity(part, note.velocity)),
                              channel,
                              PartId::Bass,
                              note.length,
                              0};
        actions.push_back({ActionKind::Timed, event});
    });
}

void PerformanceEngine::addCompActions(const EngineSettings& settings, double start, double end) noexcept
{
    const PartSettings& part = settings.parts[indexOf(PartId::Comp)];
    if (!part.enabled || !isAudible(settings.parts, PartId::Comp))
        return;
    syncLiveChord(settings);
    const AnalyzedProgression* source = improv.source();
    if (source == nullptr)
        return;

    CompSettings compSettings = settings.comp;
    compSettings.meter = clockBlock.meter;
    comp.generate(compSettings, *source, start, end, [&](const CompNote& note) {
        const NoteEvent event{note.ppq,
                              static_cast<std::uint8_t>(transposedNote(part, note.pitch)),
                              static_cast<std::uint8_t>(scaledVelocity(part, note.velocity)),
                              static_cast<std::uint8_t>(channelOf(settings, PartId::Comp, note.voice)),
                              PartId::Comp,
                              note.length,
                              note.voice};
        actions.push_back({ActionKind::Timed, event});
    });
}

void PerformanceEngine::addDrumActions(const EngineSettings& settings, double start, double end) noexcept
{
    const PartSettings& part = settings.parts[indexOf(PartId::Drums)];
    if (!part.enabled || !isAudible(settings.parts, PartId::Drums))
        return;

    DrumSettings drums = settings.drums;
    drums.meter = clockBlock.meter;
    const auto channel = static_cast<std::uint8_t>(channelOf(settings, PartId::Drums, 0));
    DrumEngine::generate(drums, start, end, [&](const DrumNote& note) {
        const NoteEvent event{note.ppq,
                              static_cast<std::uint8_t>(transposedNote(part, note.pitch)),
                              static_cast<std::uint8_t>(scaledVelocity(part, note.velocity)),
                              channel,
                              PartId::Drums,
                              note.length,
                              0};
        actions.push_back({ActionKind::Timed, event});
    });
}

void PerformanceEngine::syncLiveChord(const EngineSettings& settings) noexcept
{
    const bool live = settings.chordSource == ChordSource::LiveMidi;
    improv.useLiveChords(live);
    if (live && progressionPlayer.hasChord() && (!hasImprovChord || !(progressionPlayer.currentChord() == improvChord)))
    {
        improvChord = progressionPlayer.currentChord();
        hasImprovChord = true;
        improv.setLiveChord(improvChord);
    }
}

void PerformanceEngine::renderImprovisation(const EngineSettings& settings, const ClockSegment& segment,
                                            double samplesPerQuarter, MidiNoteMessages& output) noexcept
{
    const std::int64_t blockStart = improvSample;
    improvSample += segment.numSamples;
    improvActive = settings.parts[indexOf(PartId::Improv)].enabled;
    if (!improvActive || segment.numSamples <= 0 || samplesPerQuarter <= 0.0)
        return;

    syncLiveChord(settings);
    improvEvents.clear();
    updateAnchor(segment, samplesPerQuarter, blockStart);

    std::array<LeadEvent, kMaxLeadEvents> leads{};
    int leadCount = 0;
    for (const LeadEvent& event : leadInput)
    {
        if (event.sample < segment.sampleStart || event.sample >= segment.sampleStart + segment.numSamples)
            continue;
        LeadEvent placed = event;
        placed.sample = blockStart + (event.sample - segment.sampleStart);
        leads[static_cast<std::size_t>(leadCount++)] = placed;
    }

    ImprovSettings improvSettings = settings.improv;
    improvSettings.meter = clockBlock.meter;
    const StageTiming timing{anchorSamplesPerQuarter, sampleRate, anchorSample, anchorPpq};
    improv.render(improvSettings, timing, blockStart, segment.numSamples, leads.data(), leadCount, soundingNotes.data(),
                  soundingNoteCount, improvEvents);
    recordLeads(leads.data(), leadCount);
    emitImprovisation(settings, segment, blockStart, output);
}

void PerformanceEngine::recordLeads(const LeadEvent* leads, int count) noexcept
{
    for (int index = 0; index < count; ++index)
    {
        const LeadEvent& lead = leads[index];
        if (!lead.on)
            continue;
        const double ppq = anchorPpq + static_cast<double>(lead.sample - anchorSample) / anchorSamplesPerQuarter;
        visuals.push_back({ppq, kHeldLengthUnknown, lead.note, lead.velocity, kLeadVisualSource, 0});
    }
}

void PerformanceEngine::updateAnchor(const ClockSegment& segment, double samplesPerQuarter,
                                     std::int64_t blockStart) noexcept
{
    if (anchored)
    {
        const double expected =
            anchorPpq + static_cast<double>(blockStart - anchorSample) / anchorSamplesPerQuarter;
        if (std::abs(expected - segment.ppqStart) <= kAnchorToleranceBeats)
        {
            if (samplesPerQuarter != anchorSamplesPerQuarter)
            {
                anchorPpq = expected;
                anchorSample = blockStart;
                anchorSamplesPerQuarter = samplesPerQuarter;
            }
            return;
        }
        improv.flush(blockStart, improvEvents);
    }
    anchorSample = blockStart;
    anchorPpq = segment.ppqStart;
    anchorSamplesPerQuarter = samplesPerQuarter;
    anchored = true;
}

void PerformanceEngine::emitImprovisation(const EngineSettings& settings, const ClockSegment& segment,
                                          std::int64_t blockStart, MidiNoteMessages& output) noexcept
{
    const PartSettings& part = settings.parts[indexOf(PartId::Improv)];
    const bool audible = isAudible(settings.parts, PartId::Improv);
    const auto channel = static_cast<std::uint8_t>(channelOf(settings, PartId::Improv, 0));
    const int lastOffset = segment.sampleStart + segment.numSamples - 1;

    for (const ExpressionEvent& event : improvEvents)
    {
        const int offset = std::clamp(segment.sampleStart + static_cast<int>(event.sample - blockStart),
                                      segment.sampleStart, lastOffset);
        const std::size_t before = output.size();
        switch (event.kind)
        {
        case ExpressionEventKind::NoteOn:
        {
            if (!audible)
                continue;
            const auto note = static_cast<std::uint8_t>(transposedNote(part, event.data));
            const auto velocity = static_cast<std::uint8_t>(scaledVelocity(part, event.value));
            if (!scheduler.startNote(offset, channel, note, velocity, PartId::Improv, output))
                continue;
            const double ppq = anchorPpq + static_cast<double>(event.sample - anchorSample) / anchorSamplesPerQuarter;
            recordVisual({ppq, note, velocity, channel, PartId::Improv, event.beats, 0});
            break;
        }
        case ExpressionEventKind::NoteOff:
            scheduler.stopNote(offset, channel, transposedNote(part, event.data), output);
            break;
        case ExpressionEventKind::PitchBend:
        case ExpressionEventKind::Controller:
            if (audible)
                controls.push_back({offset, channel,
                                    event.kind == ExpressionEventKind::PitchBend ? ControlKind::PitchBend
                                                                                  : ControlKind::Controller,
                                    event.data, event.value, PartId::Improv});
            continue;
        }

        const auto first = output.begin() + static_cast<std::ptrdiff_t>(before);
        const auto position = std::upper_bound(output.begin(), first, offset,
                                               [](int value, const MidiNoteMessage& message) {
                                                   return value < message.sampleOffset;
                                               });
        std::rotate(position, first, output.end());
    }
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

void PerformanceEngine::fillPlannedPhrase(ChordVoiceSnapshot& snapshot, double ppq) const noexcept
{
    snapshot.plannedCount = 0;
    if (!improvActive)
        return;
    improv.stage().visitPlanned(ppq, ppq + kPlanLookaheadBeats, [&snapshot](const PlannedNote& note) {
        if (snapshot.plannedCount >= kMaxPlannedNotes)
            return;
        for (int index = 0; index < snapshot.plannedCount; ++index)
        {
            const auto& existing = snapshot.planned[static_cast<std::size_t>(index)];
            if (existing.ppq == note.ppq && existing.note == note.note)
                return;
        }
        snapshot.planned[snapshot.plannedCount++] = {note.ppq, note.length, note.note, note.motif, note.structural};
    });
}

void PerformanceEngine::fillSnapshot(ChordVoiceSnapshot& snapshot, double ppq, std::uint32_t revision) const noexcept
{
    snapshot = ChordVoiceSnapshot{};
    snapshot.ppq = ppq;
    snapshot.beatsPerMinute = static_cast<float>(tempo());
    snapshot.beatsPerBar = static_cast<float>(clockBlock.meter.beatsPerBar());
    snapshot.progressionRevision = revision;
    snapshot.playing = clockBlock.isPlaying;
    if (activeSongMode && activeSongPlan)
    {
        const double beatsPerBar = activeSongPlan->meter.beatsPerBar();
        const int bar = std::clamp(static_cast<int>(std::floor(ppq / beatsPerBar)), 0,
                                   activeSongPlan->totalBars - 1);
        const BarContext context = SongConductor::contextFor(*activeSongPlan, bar);
        snapshot.sectionType = static_cast<std::uint8_t>(context.sectionType);
        snapshot.sectionIndex = context.sectionIndex;
        snapshot.barInSection = context.barInSection;
        snapshot.barsInSection = context.barsInSection;
        snapshot.intensity = SectionProfile::intensityAt(*activeSongPlan, bar, ppq - bar * beatsPerBar,
                                                         beatsPerBar);
        snapshot.songBars = activeSongPlan->totalBars;
        snapshot.songBar = static_cast<std::uint16_t>(bar);
    }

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

    fillPlannedPhrase(snapshot, ppq);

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
