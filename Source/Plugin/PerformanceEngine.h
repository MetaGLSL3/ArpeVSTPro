#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "Core/Band/CompEngine.h"
#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Improv/ImprovEngine.h"
#include "Core/Improv/ImprovSettings.h"
#include "Core/Performance/NoteStreamGuard.h"
#include "Core/Performance/NoteTracker.h"
#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Core/Snapshot/NoteVisualEvent.h"
#include "Core/Song/BarContext.h"
#include "Core/Song/SongPlan.h"
#include "Core/Song/SongRenderer.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Plugin/Midi/ProgramChangeSender.h"
#include "Plugin/ParameterCache.h"
#include "Plugin/TransportClock.h"

namespace arpe
{
class PerformanceEngine
{
public:
    static constexpr std::uint8_t kVoiceVelocity = 90;
    static constexpr int kMaxActions = 1024;
    static constexpr std::size_t kMaxSoundingNotes = kMaxPendingEvents + kMaxVoices;
    static constexpr int kMaxVisualEvents = 512;
    static constexpr int kMaxLeadEvents = 256;
    static constexpr double kAnchorToleranceBeats = 0.01;
    static constexpr double kPlanLookaheadBeats = 8.0;

    using VisualEvents = FixedVector<NoteVisualEvent, kMaxVisualEvents>;

    void prepare(double sampleRate) noexcept;
    void setProgression(const AnalyzedProgression& analyzed) noexcept;
    void setLiveChord(const Chord& chord) noexcept;
    void requestRelease() noexcept;
    void process(const EngineSettings& settings, const HostTransport& host, int numSamples, std::size_t messageBudget,
                 MidiNoteMessages& output) noexcept;
    void releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept;
    void setLeadInput(const LeadEvent* events, int count) noexcept;
    void setSongPlan(const SongPlan* plan, const SongRenderSettings& settings) noexcept;
    void clearSongPlan() noexcept;
    const SongPlan& currentSongPlan() const noexcept
    {
        static const SongPlan empty{};
        return activeSongPlan ? *activeSongPlan : empty;
    }
    bool songModeActive() const noexcept { return activeSongMode; }
    BarContext barContext(int bar) const noexcept;
    const MidiControlMessages& controlMessages() const noexcept { return controls; }
    const MidiControlMessages& programMessages() const noexcept { return programs; }
    void requestProgramResend() noexcept { programSender.requestResend(); }
    static PartPrograms programsOf(const EngineSettings& settings) noexcept;
    const ImprovEngine& improvEngine() const noexcept { return improv; }

    void beginBlock() noexcept { visuals.clear(); }
    const VisualEvents& visualEvents() const noexcept { return visuals; }
    void fillSnapshot(ChordVoiceSnapshot& snapshot, double ppq, std::uint32_t revision) const noexcept;

    const ProgressionPlayer& player() const noexcept { return progressionPlayer; }
    const HarmonicAnalysis& harmonicAnalysis() const noexcept { return analysis; }
    const LiveKeyTracker& liveKeyTracker() const noexcept { return liveKeys; }
    const ClockBlock& lastBlock() const noexcept { return clockBlock; }
    std::size_t heldVoiceCount() const noexcept;

    static int channelFor(MidiRouting routing, PartId part, int voice) noexcept;
    static int channelOf(const EngineSettings& settings, PartId part, int voice) noexcept;

private:
    void processNotes(const EngineSettings& settings, const HostTransport& host, int numSamples,
                      std::size_t messageBudget, MidiNoteMessages& output) noexcept;
    void releaseNotes(int sampleOffset, MidiNoteMessages& output) noexcept;

    enum class ActionKind : std::uint8_t
    {
        Release,
        Hold,
        Timed
    };

    struct Action
    {
        ActionKind kind;
        NoteEvent event;
    };

    struct HeldVoice
    {
        bool active;
        std::uint8_t channel;
        std::uint8_t note;
    };

    using ChangeTimes = FixedVector<double, 2 * kMaxWaypoints + 1>;

    void applySettings(const EngineSettings& settings) noexcept;
    void processSegment(const EngineSettings& settings, const ClockSegment& segment, double samplesPerQuarter,
                        MidiNoteMessages& output) noexcept;
    void generateRange(const EngineSettings& settings, double start, double end, const BlockTiming& timing,
                       MidiNoteMessages& output) noexcept;
    void generateSongRange(const EngineSettings& settings, double start, double end, const BlockTiming& timing,
                           MidiNoteMessages& output) noexcept;
    void captureSoundingNotes(const EngineSettings& settings, const ClockSegment& segment) noexcept;
    void applyPendingSongPlan() noexcept;
    void addVoiceActions(const EngineSettings& settings, double start, double end) noexcept;
    ChangeTimes changeTimesOf(int voice, double start, double end) const noexcept;
    void addArpeggioActions(const EngineSettings& settings, double start, double end) noexcept;
    void addBassActions(const EngineSettings& settings, double start, double end) noexcept;
    void addCompActions(const EngineSettings& settings, double start, double end) noexcept;
    void addDrumActions(const EngineSettings& settings, double start, double end) noexcept;
    void syncLiveChord(const EngineSettings& settings) noexcept;
    void renderImprovisation(const EngineSettings& settings, const ClockSegment& segment, double samplesPerQuarter,
                             MidiNoteMessages& output) noexcept;
    void updateAnchor(const ClockSegment& segment, double samplesPerQuarter, std::int64_t blockStart) noexcept;
    void emitImprovisation(const EngineSettings& settings, const ClockSegment& segment, std::int64_t blockStart,
                           MidiNoteMessages& output) noexcept;
    void restartImprovisation() noexcept;
    void sortActions() noexcept;
    void performActions(const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void releaseVoices(double ppq, const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void clearHeldVoices() noexcept;
    void recordVisual(const NoteEvent& event) noexcept;
    void recordLeads(const LeadEvent* leads, int count) noexcept;
    void fillPlannedPhrase(ChordVoiceSnapshot& snapshot, double ppq) const noexcept;
    double tempo() const noexcept;

    TransportClock clock;
    ProgressionPlayer progressionPlayer;
    HarmonicAnalysis analysis;
    LiveKeyTracker liveKeys;
    ImprovEngine improv;
    CompEngine comp;
    StageEvents improvEvents;
    FixedVector<LeadEvent, kMaxLeadEvents> leadInput;
    std::array<SoundingNote, kMaxSoundingNotes> soundingNotes{};
    std::size_t soundingNoteCount = 0;
    MidiControlMessages controls;
    MidiControlMessages programs;
    ProgramChangeSender programSender;
    Chord improvChord{};
    bool hasImprovChord = false;
    bool improvActive = false;
    std::int64_t improvSample = 0;
    std::int64_t anchorSample = 0;
    double anchorPpq = 0.0;
    double anchorSamplesPerQuarter = 0.0;
    bool anchored = false;
    EventScheduler scheduler;
    NoteStreamGuard stream;
    ClockBlock clockBlock{};
    FixedVector<Action, kMaxActions> actions;
    std::array<HeldVoice, kMaxVoices> heldVoices{};
    VisualEvents visuals;
    double sampleRate = 44100.0;
    double settingsBpm = 120.0;

    Chord liveChord{};
    bool liveChordWaiting = false;
    bool releaseRequested = false;
    bool wasPlaying = false;
    bool hasRouting = false;
    MidiRouting routing = MidiRouting::ByPart;
    PartRouteSet routes{};
    const SongPlan* activeSongPlan = nullptr;
    const SongPlan* pendingSongPlan = nullptr;
    SongRenderSettings songRenderSettings{};
    SongRenderer songRenderer{};
    bool activeSongMode = false;
    bool pendingSongMode = false;
    int activeSongBar = -1;
};
}
