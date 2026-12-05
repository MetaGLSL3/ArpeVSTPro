#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Harmony/VoiceLeader.h"
#include "Core/Song/SongPlan.h"
#include "Core/Theory/Chord.h"

namespace arpe
{
enum class CadenceTarget : std::uint8_t
{
    Unchanged,
    Dominant,
    DominantOrSeventh,
    DominantSeventh,
    Tonic,
    TonicOrSubdominant,
    SeventhOrSubdominant
};

struct PlannedChord
{
    ChordSlot slot;
    SongKey key;
};

using SectionChords = std::vector<PlannedChord>;

class HarmonyPlanner
{
public:
    static constexpr int kDominantInterval = 7;
    static constexpr int kSubdominantInterval = 5;
    static constexpr int kModulationShift = 2;
    static constexpr float kSongRegisterPull = 0.1f;

    static CadenceTarget cadenceRule(SectionType from, std::optional<SectionType> to,
                                     const std::optional<Chord>& nextFirst, SongKey nextKey) noexcept;
    static bool satisfies(const Chord& chord, CadenceTarget target, SongKey key, bool blues) noexcept;
    static Chord cadenceChord(CadenceTarget target, SongKey key, const Chord& replaced, bool blues) noexcept;
    static Chord tonicChord(SongKey key, bool seventh, bool blues) noexcept;
    static Chord dominantSeventh(SongKey key) noexcept;
    static bool isTonic(const Chord& chord, SongKey key, bool blues) noexcept;

    static bool allowsModulation(const SongSettings& settings) noexcept;
    static void assignKeyShifts(std::vector<SongSection>& sections, const SongSettings& settings) noexcept;
    static SongKey sectionKey(SongKey key, const SongSection& section) noexcept;

    static void applyCadences(const std::vector<SongSection>& sections, std::vector<SectionChords>& chords, SongEnd end,
                              bool blues, double beatsPerBar);
    static ChordTransition classify(const SongChord& from, const SongChord& to) noexcept;
    static void annotate(SongPlan& plan) noexcept;

    static Chord nextChord(const SongPlan& plan, std::size_t index) noexcept;
    static double beatsUntilChange(const SongPlan& plan, std::size_t index, double beat) noexcept;
    static std::vector<Voicing> voiceChain(const SongPlan& plan, const VoicingSettings& settings);
};
}
