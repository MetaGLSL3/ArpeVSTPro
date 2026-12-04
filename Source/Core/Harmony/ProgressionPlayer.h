#pragma once

#include <array>
#include <cstdint>

#include "Core/Constants.h"
#include "Core/Harmony/PathPlanner.h"
#include "Core/Harmony/VoiceLeader.h"
#include "Core/Theory/Chord.h"

namespace arpe
{
enum class ChordSource : std::uint8_t
{
    Progression,
    LiveMidi
};

enum class LiveQuantize : std::uint8_t
{
    Off,
    Quarter,
    Half,
    Bar
};

struct VoicingSettings
{
    int voiceCount = 4;
    int low = kDefaultLowNote;
    int high = kDefaultHighNote;
    LeadingMode mode = LeadingMode::ResolutionRules;
    float temperature = 1.0f;
    std::uint64_t seed = 1;

    friend bool operator==(const VoicingSettings&, const VoicingSettings&) = default;
};

struct PathSettings
{
    float span = 0.25f;
    float step = 0.25f;
    std::array<PathStyle, kMaxVoices> styles{};

    friend bool operator==(const PathSettings&, const PathSettings&) = default;
};

struct ProgressionPosition
{
    int chordIndex;
    double beatInChord;
    std::int64_t cycle;
    double chordStart;
};

class ProgressionPlayer
{
public:
    static constexpr double kDefaultBarBeats = 4.0;

    using VoicePaths = std::array<VoicePath, kMaxVoices>;

    void setProgression(const Progression& newProgression) noexcept;
    void setVoicingSettings(const VoicingSettings& settings) noexcept;
    void setPathSettings(const PathSettings& settings) noexcept;
    void setBarBeats(double beats) noexcept;
    void setChordSource(ChordSource newSource) noexcept;
    void setLiveQuantize(LiveQuantize newQuantize) noexcept;
    void receiveLiveChord(const Chord& chord, double ppq) noexcept;

    ProgressionPosition locate(double ppq) const noexcept;
    void update(double ppq) noexcept;

    bool hasChord() const noexcept { return active; }
    bool hasPendingChord() const noexcept { return pendingWaiting; }
    const Chord& currentChord() const noexcept { return current; }
    const Chord& nextChord() const noexcept { return next; }
    float currentLength() const noexcept { return currentChordLength; }
    float nextLength() const noexcept { return nextChordLength; }
    const ProgressionPosition& position() const noexcept { return currentPosition; }
    const Voicing& currentVoicing() const noexcept { return heldVoicing; }
    const Voicing& nextVoicing() const noexcept { return upcomingVoicing; }
    const VoicePaths& paths() const noexcept { return voicePaths; }
    bool carriesPreviousPaths() const noexcept { return hasPreviousPaths; }
    const VoicePaths& carriedPaths() const noexcept { return previousPaths; }
    float carriedLength() const noexcept { return previousChordLength; }
    double pendingStart() const noexcept { return pendingBoundary; }
    double cycleStart() const noexcept;
    double chordEnd() const noexcept;
    int chainLength() const noexcept { return builtChain; }
    int soundingNote(int voice, double beatInChord) const noexcept;
    Voicing soundingNotes(double beatInChord) const noexcept;

private:
    void invalidateChain() noexcept;
    void extendChain() noexcept;
    void updateProgression(double ppq) noexcept;
    void planProgressionChord() noexcept;
    void updateLive(double ppq) noexcept;
    void takePendingChord(double start) noexcept;
    void planPaths() noexcept;
    double quantum() const noexcept;
    double boundaryAfter(double ppq) const noexcept;
    VoiceLeadingRequest requestBetween(const Voicing& source, const Chord& from, const Chord& to,
                                       std::uint64_t position) const noexcept;
    int clampedVoiceCount() const noexcept;

    Progression progression{};
    VoicingSettings voicingSettings{};
    PathSettings pathSettings{};
    ChordSource source = ChordSource::Progression;
    LiveQuantize quantize = LiveQuantize::Quarter;
    double barBeats = kDefaultBarBeats;

    std::array<double, kMaxChords + 1> chordStarts{};
    double loopLength = 0.0;
    std::array<Voicing, kMaxChords> chain{};
    int builtChain = 0;
    VoiceLeader leader;

    bool active = false;
    bool pathsDirty = true;
    int plannedIndex = -1;
    std::int64_t plannedCycle = 0;
    ProgressionPosition currentPosition{};
    Chord current{};
    Chord next{};
    float currentChordLength = 0.0f;
    float nextChordLength = 0.0f;
    Voicing heldVoicing;
    Voicing upcomingVoicing;
    VoicePaths voicePaths{};
    VoicePaths previousPaths{};
    float previousChordLength = 0.0f;
    bool hasPreviousPaths = false;

    bool liveChordActive = false;
    bool liveVoicingDirty = false;
    bool pendingWaiting = false;
    Chord pending{};
    double pendingBoundary = 0.0;
};
}
