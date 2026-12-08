#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Constants.h"
#include "Core/Improv/ClashChecker.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct SlotMasks
{
    std::uint16_t chordTones = 0;
    std::uint16_t allowed = 0;
    std::uint16_t avoided = 0;
    std::uint16_t chromatic = 0;
    std::uint16_t intentionalTensions = 0;
};

struct SafetyContext
{
    static constexpr std::size_t kSongMaskCacheSize = 32;

    struct SongMaskCacheEntry
    {
        int chordIndex = -1;
        std::int64_t cycle = 0;
        SlotMasks masks{};
        bool ready = false;
    };

    const AnalyzedProgression* source = nullptr;
    const SongPlan* songPlan = nullptr;
    ImprovStyle style = ImprovStyle::Bebop;
    ImprovSafety safety = ImprovSafety::Strict;
    int low = 0;
    int high = 127;
    Meter meter{};
    const SoundingNote* others = nullptr;
    std::size_t otherCount = 0;

    const SlotMasks& masks(std::size_t slot) const noexcept;
    SlotMasks masksAt(double ppq) const noexcept;

private:
    mutable std::array<SlotMasks, kMaxChords> cache{};
    mutable std::array<bool, kMaxChords> ready{};
    mutable std::array<SongMaskCacheEntry, kSongMaskCacheSize> songCache{};
};

struct SafetyStats
{
    int repairs = 0;
    int restsInserted = 0;
    std::array<int, kWrongNoteKinds> repairsByFailure{};
    std::array<int, kWrongNoteKinds> restsByFailure{};
    std::array<int, kPartCount> clashesByPart{};
};

class NoteSafetyGuard
{
public:
    static constexpr double kMinimumShortenedBeats = 1.0 / 8.0;
    static constexpr double kResolveWindowBeats = 1.0;
    static constexpr double kChromaticMaximumBeats = 0.5;
    static constexpr int kMaximumRepairDistance = 2;
    static constexpr int kMaximumPasses = 4;
    static constexpr double kEpsilon = 1.0e-6;

    static SlotMasks masksOf(const AnalyzedProgression& source, std::size_t slot, ImprovStyle style) noexcept;
    static WrongNote classify(const SafetyContext& context, const PlannedNote* notes, std::size_t count,
                              std::size_t index, PartId* clashSource = nullptr) noexcept;
    static bool resolvesChromatic(const SafetyContext& context, const PlannedNote* notes, std::size_t count,
                                  std::size_t index) noexcept;
    static bool moveToAllowed(const SafetyContext& context, PlannedNote& note) noexcept;
    static void clipAtChange(const SafetyContext& context, PlannedNote& note) noexcept;
    static SafetyStats apply(const SafetyContext& context, PhrasePlan& plan) noexcept;
};
}
