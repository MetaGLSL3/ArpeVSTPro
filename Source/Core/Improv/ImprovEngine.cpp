#include "Core/Improv/ImprovEngine.h"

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

void ImprovEngine::setLiveChord(const Chord& chord) noexcept
{
    liveProgression.progression.slots.clear();
    liveProgression.progression.slots.push_back(ChordSlot{chord, kLiveChordBeats});
    liveProgression.progression.revision = ++liveRevision;
    liveProgression.analysis = KeyAnalyzer::analyze(liveProgression.progression);
    hasLive = true;
}

const AnalyzedProgression* ImprovEngine::source() const noexcept
{
    if (liveMode)
        return hasLive ? &liveProgression : nullptr;
    return hasProgression ? &progression : nullptr;
}

void ImprovEngine::render(const ImprovSettings& settings, const StageTiming& timing, std::int64_t blockStart,
                          int numSamples, const LeadEvent* leads, int leadCount, StageEvents& output) noexcept
{
    PhraseRequest request;
    request.source = source();
    request.settings = settings;
    request.style = styleProfile(settings.style);
    expression.render(request, timing, blockStart, numSamples, leads, leadCount, output);
}

void ImprovEngine::flush(std::int64_t sample, StageEvents& output) noexcept
{
    expression.flush(sample, output);
}
}
