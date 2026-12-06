#pragma once

#include <array>
#include <cstdint>

#include "Core/Constants.h"

namespace arpe
{
struct SnapshotWaypoint
{
    float beat;
    std::uint8_t note;
    std::uint8_t flags;
};

struct VoiceState
{
    std::uint8_t currentNote;
    std::uint8_t sourceNote;
    std::uint8_t targetNote;
    std::uint8_t resolvedStyle;
    std::uint8_t waypointCount;
    std::array<SnapshotWaypoint, kMaxWaypoints> waypoints;
};

struct PlannedPhraseNote
{
    double ppq;
    float length;
    std::uint8_t note;
    std::uint8_t motif;
    bool structural;
};

inline constexpr int kMaxPlannedNotes = 48;

struct ChordVoiceSnapshot
{
    double ppq;
    double beatInChord;
    float chordLength;
    float beatsPerMinute;
    float beatsPerBar;
    std::uint32_t chordIndex;
    std::uint32_t progressionRevision;
    std::uint16_t currentChordMask;
    std::uint16_t nextChordMask;
    std::uint16_t scaleMask;
    std::uint8_t currentRoot;
    std::uint8_t currentQuality;
    std::uint8_t nextRoot;
    std::uint8_t nextQuality;
    std::uint8_t voiceCount;
    bool playing;
    std::array<VoiceState, kMaxVoices> voices;
    std::uint8_t plannedCount;
    std::array<PlannedPhraseNote, kMaxPlannedNotes> planned;
    std::uint8_t sectionType = 0;
    std::uint8_t sectionIndex = 0;
    std::uint16_t barInSection = 0;
    std::uint16_t barsInSection = 0;
    float intensity = 0.0f;
    std::uint16_t songBars = 0;
    std::uint16_t songBar = 0;
};
}
