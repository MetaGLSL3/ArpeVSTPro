#include "Core/Improv/ImprovEngine.h"

#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Improv/PhraseStyle.h"

namespace arpe
{
void ImprovEngine::reset() noexcept
{
    expression.reset();
}

void ImprovEngine::setProgression(const AnalyzedProgression& analyzed) noexcept
{
    progression = analyzed;
    hasProgression = progression.progression.slots.size() > 0;
}

void ImprovEngine::setSongPlan(const SongPlan* plan) noexcept
{
    songPlan = plan;
    ++songRevision;
    expression.reset();
}

void ImprovEngine::setLiveChord(const Chord& chord) noexcept
{
    liveMode = true;
    liveProgression.progression.slots.clear();
    liveProgression.progression.slots.push_back(ChordSlot{chord, kLiveChordBeats});
    liveProgression.progression.revision = ++liveRevision;
    liveProgression.analysis = KeyAnalyzer::analyze(liveProgression.progression);
    liveProgression.allowedLimit = kFullPitchClassMask;
    hasLive = true;
}

void ImprovEngine::setLiveChords(const Chord& first, const Chord& second, ImprovStyle style) noexcept
{
    setLiveChord(first);
    if (first == second)
        return;
    AnalyzedProgression other;
    other.progression.slots.push_back(ChordSlot{second, kLiveChordBeats});
    other.analysis = KeyAnalyzer::analyze(other.progression);
    const SlotMasks firstMasks = NoteSafetyGuard::masksOf(liveProgression, 0, style);
    const SlotMasks secondMasks = NoteSafetyGuard::masksOf(other, 0, style);
    liveProgression.allowedLimit = static_cast<std::uint16_t>(firstMasks.allowed & secondMasks.allowed);
}

const AnalyzedProgression* ImprovEngine::source() const noexcept
{
    if (liveMode)
        return hasLive ? &liveProgression : nullptr;
    return hasProgression ? &progression : nullptr;
}

void ImprovEngine::render(const ImprovSettings& settings, const StageTiming& timing, std::int64_t blockStart,
                          int numSamples, const LeadEvent* leads, int leadCount, const SoundingNote* soundingNotes,
                          std::size_t soundingCount, StageEvents& output) noexcept
{
    PhraseRequest request;
    request.source = source();
    request.songPlan = liveMode ? nullptr : songPlan;
    request.soundingNotes = soundingNotes;
    request.soundingCount = soundingCount;
    request.songRevision = songRevision;
    request.arcPlanning = liveMode || request.songPlan != nullptr;
    request.settings = settings;
    request.style = styleProfile(settings.style);
    expression.render(request, timing, blockStart, numSamples, leads, leadCount, output);
}

void ImprovEngine::flush(std::int64_t sample, StageEvents& output) noexcept
{
    expression.flush(sample, output);
}
}
