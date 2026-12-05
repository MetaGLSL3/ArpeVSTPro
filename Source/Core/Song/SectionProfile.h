#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Core/Parts/PartId.h"
#include "Core/Song/SongPlan.h"
#include "Core/Song/SongTypes.h"

namespace arpe
{
enum class PartPresence : std::uint8_t
{
    Off,
    On,
    FollowSetting,
    EntersHalfway
};

enum class BassFigure : std::uint8_t
{
    Normal,
    Eighths,
    RootPedal
};

enum class CompFeel : std::uint8_t
{
    Normal,
    Light,
    Wide,
    Sparse
};

enum class DrumFeel : std::uint8_t
{
    Normal,
    HatOrRimKickHalfway,
    SnareBuild,
    HalfTime,
    KickOrRim,
    ThinOut
};

enum class GrooveLetter : std::uint8_t
{
    A,
    B,
    C,
    D
};

struct GrooveChange
{
    GrooveLetter first;
    GrooveLetter second;
    int secondFromBarsBeforeEnd;
    float secondFromFraction;
};

struct SectionProfileRow
{
    std::array<PartPresence, kPartCount> parts;
    bool softVoices;
    int topVoiceLift;
    int arpRateFactor;
    int arpDoubleRateBarsBeforeEnd;
    BassFigure bass;
    CompFeel comp;
    DrumFeel drums;
    int snareBuildBars;
    float intensityStart;
    float intensityEnd;
    GrooveChange groove;
};

class SectionMatrix
{
public:
    static constexpr std::size_t kCellCount = static_cast<std::size_t>(kSectionTypeCount) * kPartCount;

    SectionMatrix() noexcept;

    bool active(SectionType section, PartId part) const noexcept;
    void set(SectionType section, PartId part, bool on) noexcept;
    bool overrides(SectionType section, PartId part) const noexcept;
    bool isDefault() const noexcept;

    std::string toString() const;
    static std::optional<SectionMatrix> fromString(std::string_view text) noexcept;

    friend bool operator==(const SectionMatrix&, const SectionMatrix&) = default;

private:
    std::array<std::array<bool, kPartCount>, kSectionTypeCount> cells{};
};

class SectionProfile
{
public:
    static constexpr float kMaximumJump = 0.4f;
    static constexpr float kMaximumJumpIntoChorus = 0.6f;
    static constexpr float kMaximumDropIntoBreakdown = 0.55f;
    static constexpr float kHalfway = 0.5f;

    static const SectionProfileRow& row(SectionType section) noexcept;
    static bool defaultActive(SectionType section, PartId part) noexcept;
    static bool partActive(SectionType section, PartId part, int barInSection, int barsInSection,
                           const SectionMatrix* matrix = nullptr) noexcept;
    static GrooveLetter grooveAt(SectionType section, int barInSection, int barsInSection) noexcept;

    static void assignIntensities(std::vector<SongSection>& sections) noexcept;
    static float intensityAt(const SongPlan& plan, int bar, double beat, double beatsPerBar) noexcept;
    static float improvIntensityAt(const SongPlan& plan, int bar, double beat, double beatsPerBar) noexcept;
};
}
