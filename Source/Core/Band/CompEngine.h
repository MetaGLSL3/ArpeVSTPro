#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Improv/ImprovTypes.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
enum class CompVoicing : std::uint8_t
{
    Shell,
    RootlessA,
    RootlessB,
    Close,
    Drop2,
    Quartal,
    Triad
};

inline constexpr int kCompVoicingCount = 7;

enum class CompPattern : std::uint8_t
{
    Sustained,
    Charleston,
    SwingComp,
    Bossa,
    PopEighths,
    Stabs,
    OffbeatSkank,
    ArpeggiatedPad,
    FollowStyle
};

inline constexpr int kCompPatternCount = 9;

struct CompSettings
{
    static constexpr int kDefaultLow = 48;
    static constexpr int kDefaultHigh = 79;
    static constexpr float kDefaultDensity = 0.5f;

    CompVoicing voicing = CompVoicing::RootlessA;
    CompPattern pattern = CompPattern::FollowStyle;
    ImprovStyle followed = ImprovStyle::Bebop;
    int low = kDefaultLow;
    int high = kDefaultHigh;
    float density = kDefaultDensity;
    Meter meter{};
    std::uint64_t seed = 1;
    bool rolled = false;
    float rollSpreadMs = 0.0f;
    bool sectionAware = false;

    friend bool operator==(const CompSettings&, const CompSettings&) = default;
};

inline constexpr int kMaxCompVoices = 4;
using CompChord = FixedVector<int, kMaxCompVoices>;

struct CompNote
{
    double ppq = 0.0;
    float length = 0.0f;
    std::uint8_t pitch = 0;
    std::uint8_t velocity = 0;
    std::uint8_t voice = 0;
    float offsetMs = 0.0f;
};

inline constexpr int kMaxCompNotesPerBar = 128;
using CompBar = FixedVector<CompNote, kMaxCompNotesPerBar>;

class CompEngine
{
public:
    static constexpr int kMinimumSpan = 24;
    static constexpr int kCoreVelocity = 84;
    static constexpr int kLightVelocity = 72;
    static constexpr int kStabVelocity = 96;

    static CompPattern resolve(CompPattern pattern, ImprovStyle followed) noexcept;
    static void normalizeRange(int& low, int& high) noexcept;
    static CompChord structure(const Chord& chord, CompVoicing type) noexcept;
    static CompChord place(const Chord& chord, CompVoicing type, int low, int high) noexcept;
    static CompChord lead(const CompChord& previous, const Chord& from, const Chord& to, CompVoicing type, int low,
                          int high) noexcept;

    void prepare(const CompSettings& settings, const AnalyzedProgression& source) noexcept;
    const CompChord& voicingOf(int slot) const noexcept;
    void planBar(const CompSettings& settings, const AnalyzedProgression& source, std::int64_t bar,
                 CompBar& output) const noexcept;

    template <typename Emit>
    void generate(const CompSettings& settings, const AnalyzedProgression& source, double start, double end,
                  Emit&& emit) noexcept
    {
        if (!(end > start) || source.progression.slots.size() == 0)
            return;
        prepare(settings, source);
        const std::int64_t first = settings.meter.barIndex(start);
        const std::int64_t last =
            settings.meter.barIndex(std::nextafter(end, -std::numeric_limits<double>::infinity()));
        CompBar notes;
        for (std::int64_t bar = first; bar <= last; ++bar)
        {
            notes.clear();
            planBar(settings, source, bar, notes);
            for (const CompNote& note : notes)
                if (note.ppq >= start && note.ppq < end)
                    emit(note);
        }
    }

private:
    std::array<CompChord, kMaxChords> chain{};
    const AnalyzedProgression* preparedSource = nullptr;
    std::uint32_t preparedRevision = 0;
    std::size_t preparedSlots = 0;
    CompVoicing preparedVoicing = CompVoicing::RootlessA;
    int preparedLow = -1;
    int preparedHigh = -1;
};
}
