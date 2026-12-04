#include "Core/Harmony/ProgressionPlayer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "Core/Random.h"

namespace arpe
{
namespace
{
constexpr double kQuarterBeats = 1.0;
constexpr double kHalfBeats = 2.0;
constexpr std::uint64_t kProgressionVoicingStream = 0;
constexpr std::uint64_t kLiveVoicingStream = 1;
}

void ProgressionPlayer::setProgression(const Progression& newProgression) noexcept
{
    progression = newProgression;
    loopLength = 0.0;
    chordStarts[0] = 0.0;

    for (std::size_t index = 0; index < progression.slots.size(); ++index)
    {
        loopLength += static_cast<double>(progression.slots[index].lengthInBeats);
        chordStarts[index + 1] = loopLength;
    }

    invalidateChain();
}

void ProgressionPlayer::setVoicingSettings(const VoicingSettings& settings) noexcept
{
    if (settings == voicingSettings)
        return;

    voicingSettings = settings;
    invalidateChain();
    liveVoicingDirty = liveChordActive;
}

void ProgressionPlayer::setPathSettings(const PathSettings& settings) noexcept
{
    if (settings == pathSettings)
        return;

    pathSettings = settings;
    pathsDirty = true;
}

void ProgressionPlayer::setBarBeats(double beats) noexcept
{
    barBeats = beats > 0.0 ? beats : kDefaultBarBeats;
}

void ProgressionPlayer::setChordSource(ChordSource newSource) noexcept
{
    if (newSource == source)
        return;

    source = newSource;
    active = false;
    hasPreviousPaths = false;
    liveChordActive = false;
    pendingWaiting = false;
    plannedIndex = -1;
    pathsDirty = true;
    heldVoicing.clear();
    upcomingVoicing.clear();
}

void ProgressionPlayer::setLiveQuantize(LiveQuantize newQuantize) noexcept
{
    quantize = newQuantize;
}

void ProgressionPlayer::invalidateChain() noexcept
{
    builtChain = 0;
    pathsDirty = true;
}

ProgressionPosition ProgressionPlayer::locate(double ppq) const noexcept
{
    const auto chordCount = progression.slots.size();
    if (chordCount == 0 || loopLength <= 0.0)
        return {0, 0.0, 0, 0.0};

    auto cycle = static_cast<std::int64_t>(std::floor(ppq / loopLength));
    double offset = ppq - static_cast<double>(cycle) * loopLength;

    if (offset < 0.0)
    {
        offset += loopLength;
        --cycle;
    }
    if (offset >= loopLength)
    {
        offset -= loopLength;
        ++cycle;
    }

    const auto firstAfter = std::upper_bound(chordStarts.begin() + 1, chordStarts.begin() + chordCount + 1, offset);
    const auto index = static_cast<int>(firstAfter - chordStarts.begin()) - 1;
    const double chordStart = chordStarts[static_cast<std::size_t>(index)];

    return {index, offset - chordStart, cycle, static_cast<double>(cycle) * loopLength + chordStart};
}

void ProgressionPlayer::update(double ppq) noexcept
{
    if (source == ChordSource::Progression)
        updateProgression(ppq);
    else
        updateLive(ppq);
}

int ProgressionPlayer::clampedVoiceCount() const noexcept
{
    return std::clamp(voicingSettings.voiceCount, kMinVoices, kMaxVoices);
}

VoiceLeadingRequest ProgressionPlayer::requestBetween(const Voicing& sourceVoicing, const Chord& from,
                                                      const Chord& to, std::uint64_t position) const noexcept
{
    const std::uint64_t stream = source == ChordSource::Progression ? kProgressionVoicingStream : kLiveVoicingStream;
    return {sourceVoicing,
            from,
            to,
            voicingSettings.low,
            voicingSettings.high,
            voicingSettings.mode,
            voicingSettings.temperature,
            Random::mix(voicingSettings.seed, position, stream)};
}

void ProgressionPlayer::extendChain() noexcept
{
    const auto chordCount = static_cast<int>(progression.slots.size());
    if (builtChain >= chordCount)
        return;

    const auto index = static_cast<std::size_t>(builtChain);

    if (builtChain == 0)
    {
        chain[0] = VoiceLeader::initialVoicing(progression.slots[0].chord, clampedVoiceCount(), voicingSettings.low,
                                               voicingSettings.high);
    }
    else
    {
        const auto request = requestBetween(chain[index - 1], progression.slots[index - 1].chord,
                                            progression.slots[index].chord, static_cast<std::uint64_t>(index));
        chain[index] = leader.solve(request).target;
    }

    ++builtChain;
}

void ProgressionPlayer::updateProgression(double ppq) noexcept
{
    if (progression.slots.size() == 0)
    {
        active = false;
        return;
    }

    extendChain();
    currentPosition = locate(ppq);

    const bool entered = currentPosition.chordIndex != plannedIndex || currentPosition.cycle != plannedCycle;
    if (entered || pathsDirty)
        planProgressionChord();
}

void ProgressionPlayer::planProgressionChord() noexcept
{
    const auto chordCount = static_cast<int>(progression.slots.size());
    const int index = currentPosition.chordIndex;
    const int nextIndex = (index + 1) % chordCount;
    const auto& currentSlot = progression.slots[static_cast<std::size_t>(index)];
    const auto& nextSlot = progression.slots[static_cast<std::size_t>(nextIndex)];

    const bool entered = index != plannedIndex || currentPosition.cycle != plannedCycle;
    if (entered)
    {
        const bool sameCycleSuccessor = index == plannedIndex + 1 && currentPosition.cycle == plannedCycle;
        const bool wrappedSuccessor =
            index == 0 && plannedIndex == chordCount - 1 && currentPosition.cycle == plannedCycle + 1;
        hasPreviousPaths = active && (sameCycleSuccessor || wrappedSuccessor);
        previousPaths = voicePaths;
        previousChordLength = currentChordLength;
    }

    current = currentSlot.chord;
    next = nextSlot.chord;
    currentChordLength = currentSlot.lengthInBeats;
    nextChordLength = nextSlot.lengthInBeats;
    active = true;

    if (builtChain > index)
        heldVoicing = chain[static_cast<std::size_t>(index)];

    const bool nextReady = builtChain > nextIndex;
    upcomingVoicing = nextReady ? chain[static_cast<std::size_t>(nextIndex)] : heldVoicing;

    planPaths();
    pathsDirty = !(builtChain > index && nextReady);
    plannedIndex = index;
    plannedCycle = currentPosition.cycle;
}

double ProgressionPlayer::quantum() const noexcept
{
    switch (quantize)
    {
    case LiveQuantize::Quarter:
        return kQuarterBeats;
    case LiveQuantize::Half:
        return kHalfBeats;
    case LiveQuantize::Bar:
        return barBeats;
    case LiveQuantize::Off:
        break;
    }
    return 0.0;
}

double ProgressionPlayer::boundaryAfter(double ppq) const noexcept
{
    const double step = quantum();
    return step > 0.0 ? std::ceil(ppq / step) * step : ppq;
}

void ProgressionPlayer::receiveLiveChord(const Chord& chord, double ppq) noexcept
{
    if (pendingWaiting && chord == pending)
        return;

    if (liveChordActive && chord == current)
    {
        if (pendingWaiting)
        {
            pendingWaiting = false;
            next = current;
            upcomingVoicing = heldVoicing;
            planPaths();
        }
        return;
    }

    pending = chord;
    pendingWaiting = true;
    pendingBoundary = boundaryAfter(ppq);

    if (!liveChordActive)
        return;

    next = pending;
    const auto position = static_cast<std::uint64_t>(std::llround(pendingBoundary / std::max(quantum(), kQuarterBeats)));
    upcomingVoicing = leader.solve(requestBetween(heldVoicing, current, pending, position)).target;
    currentChordLength = static_cast<float>(pendingBoundary - currentPosition.chordStart);
    planPaths();
}

void ProgressionPlayer::takePendingChord(double start) noexcept
{
    const bool hadChord = liveChordActive;
    hasPreviousPaths = hadChord;
    previousPaths = voicePaths;
    previousChordLength = currentChordLength;
    current = pending;
    next = pending;
    heldVoicing = hadChord ? upcomingVoicing
                           : VoiceLeader::initialVoicing(pending, clampedVoiceCount(), voicingSettings.low,
                                                         voicingSettings.high);
    upcomingVoicing = heldVoicing;
    liveChordActive = true;
    pendingWaiting = false;
    active = true;

    const auto liveLength = static_cast<float>(quantum() > 0.0 ? quantum() : barBeats);
    currentChordLength = liveLength;
    nextChordLength = liveLength;
    currentPosition = {0, 0.0, 0, start};
    planPaths();
}

void ProgressionPlayer::updateLive(double ppq) noexcept
{
    if (pendingWaiting && (!liveChordActive || ppq >= pendingBoundary))
        takePendingChord(liveChordActive ? pendingBoundary : ppq);

    if (!liveChordActive)
    {
        active = false;
        return;
    }

    if (liveVoicingDirty || pathsDirty)
    {
        if (liveVoicingDirty)
        {
            heldVoicing = VoiceLeader::initialVoicing(current, clampedVoiceCount(), voicingSettings.low,
                                                      voicingSettings.high);
            upcomingVoicing = heldVoicing;
            next = current;
            pendingWaiting = false;
            liveVoicingDirty = false;
        }
        planPaths();
    }

    currentPosition.beatInChord = ppq - currentPosition.chordStart;
}

double ProgressionPlayer::cycleStart() const noexcept
{
    if (source == ChordSource::LiveMidi)
        return 0.0;
    return static_cast<double>(currentPosition.cycle) * loopLength;
}

double ProgressionPlayer::chordEnd() const noexcept
{
    if (source == ChordSource::Progression)
        return currentPosition.chordStart + static_cast<double>(currentChordLength);
    return pendingWaiting ? pendingBoundary : std::numeric_limits<double>::infinity();
}

int ProgressionPlayer::soundingNote(int voice, double beatInChord) const noexcept
{
    const auto index = static_cast<std::size_t>(voice);

    if (hasPreviousPaths)
    {
        const VoicePath& previous = previousPaths[index];
        const double beatInPrevious = static_cast<double>(previousChordLength) + beatInChord;
        const auto pointCount = previous.points.size();
        const bool carriesOver =
            pointCount > 0 && static_cast<double>(previous.points[pointCount - 1].beat) > beatInPrevious;
        if (carriesOver)
            return PathPlanner::noteAt(previous, beatInPrevious);
    }

    return PathPlanner::noteAt(voicePaths[index], beatInChord);
}

Voicing ProgressionPlayer::soundingNotes(double beatInChord) const noexcept
{
    Voicing notes;
    const std::size_t voices = std::min(heldVoicing.size(), upcomingVoicing.size());
    for (std::size_t voice = 0; voice < voices; ++voice)
        notes.push_back(soundingNote(static_cast<int>(voice), beatInChord));
    return notes;
}

void ProgressionPlayer::planPaths() noexcept
{
    const std::size_t voices = std::min(heldVoicing.size(), upcomingVoicing.size());

    for (std::size_t voice = 0; voice < voicePaths.size(); ++voice)
    {
        if (voice >= voices)
        {
            voicePaths[voice] = VoicePath{};
            continue;
        }

        const PathRequest request{heldVoicing[voice],
                                  upcomingVoicing[voice],
                                  current,
                                  next,
                                  currentChordLength,
                                  nextChordLength,
                                  pathSettings.span,
                                  pathSettings.step,
                                  pathSettings.styles[voice]};
        voicePaths[voice] = PathPlanner::plan(request);
    }

    pathsDirty = false;
}
}
