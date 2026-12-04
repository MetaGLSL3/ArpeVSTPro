#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Performance/EventScheduler.h"
#include "Core/Performance/Improviser.h"
#include "Core/Performance/NoteTracker.h"
#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Core/Snapshot/NoteVisualEvent.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Plugin/ParameterCache.h"
#include "Plugin/TransportClock.h"

namespace arpe
{
class PerformanceEngine
{
public:
    static constexpr std::uint8_t kVoiceVelocity = 90;
    static constexpr int kMaxActions = 1024;
    static constexpr int kMaxVisualEvents = 512;

    using VisualEvents = FixedVector<NoteVisualEvent, kMaxVisualEvents>;

    void prepare(double sampleRate) noexcept;
    void setProgression(const AnalyzedProgression& analyzed) noexcept;
    void setLiveChord(const Chord& chord) noexcept;
    void requestRelease() noexcept;
    void process(const EngineSettings& settings, const HostTransport& host, int numSamples, std::size_t messageBudget,
                 MidiNoteMessages& output) noexcept;
    void releaseAll(int sampleOffset, MidiNoteMessages& output) noexcept;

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
    void addVoiceActions(const EngineSettings& settings, double start, double end) noexcept;
    ChangeTimes changeTimesOf(int voice, double start, double end) const noexcept;
    void addArpeggioActions(const EngineSettings& settings, double start, double end) noexcept;
    void addImprovisationActions(const EngineSettings& settings, double start, double end) noexcept;
    void sortActions() noexcept;
    void performActions(const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void releaseVoices(double ppq, const BlockTiming& timing, MidiNoteMessages& output) noexcept;
    void clearHeldVoices() noexcept;
    void recordVisual(const NoteEvent& event) noexcept;
    double tempo() const noexcept;

    TransportClock clock;
    ProgressionPlayer progressionPlayer;
    HarmonicAnalysis analysis;
    LiveKeyTracker liveKeys;
    Improviser improviser;
    EventScheduler scheduler;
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
};
}
