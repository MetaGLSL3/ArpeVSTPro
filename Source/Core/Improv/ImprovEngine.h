#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Improv/ExpressionStage.h"
#include "Core/Improv/ImprovSettings.h"
#include "Core/Improv/InteractionListener.h"
#include "Core/Improv/StageTypes.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Song/SongPlan.h"

namespace arpe
{
class ImprovEngine
{
public:
    static constexpr float kLiveChordBeats = 4096.0f;

    void reset() noexcept;
    void setProgression(const AnalyzedProgression& analyzed) noexcept;
    void setSongPlan(const SongPlan* plan) noexcept;
    void setLiveChord(const Chord& chord) noexcept;
    void setLiveChords(const Chord& first, const Chord& second, ImprovStyle style) noexcept;
    void useLiveChords(bool enabled) noexcept { liveMode = enabled; }

    void render(const ImprovSettings& settings, const StageTiming& timing, std::int64_t blockStart, int numSamples,
                const LeadEvent* leads, int leadCount, const SoundingNote* soundingNotes, std::size_t soundingCount,
                StageEvents& output) noexcept;
    void flush(std::int64_t sample, StageEvents& output) noexcept;

    const AnalyzedProgression* source() const noexcept;
    const ExpressionStage& stage() const noexcept { return expression; }

private:
    AnalyzedProgression progression{};
    AnalyzedProgression liveProgression{};
    bool hasProgression = false;
    bool hasLive = false;
    bool liveMode = false;
    std::uint32_t liveRevision = 0;
    const SongPlan* songPlan = nullptr;
    std::uint32_t songRevision = 0;
    ExpressionStage expression;
};
}
