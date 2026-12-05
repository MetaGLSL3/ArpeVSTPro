#include "Core/Song/SectionProfile.h"

#include <algorithm>
#include <cmath>

#include "Core/Improv/IntensityArc.h"

namespace arpe
{
namespace
{
using P = PartPresence;

constexpr int kNoBars = 0;
constexpr int kPreChorusDoubleRateBars = 1;
constexpr int kPreChorusBuildBars = 2;
constexpr int kChorusLift = 12;
constexpr int kNormalRate = 1;
constexpr int kDoubleRate = 2;
constexpr float kNeverSwitch = 2.0f;
constexpr char kOnCell = '1';
constexpr char kOffCell = '0';

constexpr GrooveChange single(GrooveLetter letter) noexcept
{
    return {letter, letter, kNoBars, kNeverSwitch};
}

constexpr std::array<SectionProfileRow, kSectionTypeCount> kRows{{
    {{P::On, P::On, P::Off, P::EntersHalfway, P::On, P::On},
     false,
     0,
     kNormalRate,
     kNoBars,
     BassFigure::Normal,
     CompFeel::Light,
     DrumFeel::HatOrRimKickHalfway,
     kNoBars,
     0.20f,
     0.40f,
     single(GrooveLetter::C)},
    {{P::On, P::FollowSetting, P::Off, P::On, P::On, P::On},
     false,
     0,
     kNormalRate,
     kNoBars,
     BassFigure::Normal,
     CompFeel::Normal,
     DrumFeel::Normal,
     kNoBars,
     0.40f,
     0.55f,
     single(GrooveLetter::A)},
    {{P::On, P::On, P::Off, P::On, P::On, P::On},
     false,
     0,
     kNormalRate,
     kPreChorusDoubleRateBars,
     BassFigure::Normal,
     CompFeel::Normal,
     DrumFeel::SnareBuild,
     kPreChorusBuildBars,
     0.55f,
     0.80f,
     {GrooveLetter::A, GrooveLetter::D, kPreChorusBuildBars, kNeverSwitch}},
    {{P::On, P::On, P::Off, P::On, P::On, P::On},
     false,
     kChorusLift,
     kDoubleRate,
     kNoBars,
     BassFigure::Eighths,
     CompFeel::Wide,
     DrumFeel::Normal,
     kNoBars,
     0.80f,
     0.95f,
     single(GrooveLetter::B)},
    {{P::On, P::Off, P::Off, P::On, P::On, P::On},
     false,
     0,
     kNormalRate,
     kNoBars,
     BassFigure::RootPedal,
     CompFeel::Sparse,
     DrumFeel::HalfTime,
     kNoBars,
     0.35f,
     0.70f,
     single(GrooveLetter::C)},
    {{P::On, P::Off, P::On, P::On, P::On, P::On},
     false,
     0,
     kNormalRate,
     kNoBars,
     BassFigure::Normal,
     CompFeel::Normal,
     DrumFeel::Normal,
     kNoBars,
     0.70f,
     0.95f,
     single(GrooveLetter::A)},
    {{P::On, P::Off, P::Off, P::EntersHalfway, P::Off, P::On},
     true,
     0,
     kNormalRate,
     kNoBars,
     BassFigure::Normal,
     CompFeel::Normal,
     DrumFeel::KickOrRim,
     kNoBars,
     0.15f,
     0.30f,
     single(GrooveLetter::C)},
    {{P::On, P::Off, P::Off, P::On, P::On, P::On},
     false,
     0,
     kNormalRate,
     kNoBars,
     BassFigure::Normal,
     CompFeel::Normal,
     DrumFeel::ThinOut,
     kNoBars,
     0.70f,
     0.10f,
     {GrooveLetter::A, GrooveLetter::C, kNoBars, SectionProfile::kHalfway}},
}};

bool presenceAllows(PartPresence presence, int barInSection, int barsInSection) noexcept
{
    switch (presence)
    {
    case PartPresence::Off:
        return false;
    case PartPresence::On:
    case PartPresence::FollowSetting:
        return true;
    case PartPresence::EntersHalfway:
        break;
    }
    return barInSection >= barsInSection / 2;
}

float jumpLimit(SectionType into, bool rising) noexcept
{
    if (into == SectionType::Chorus && rising)
        return SectionProfile::kMaximumJumpIntoChorus;
    if (into == SectionType::Breakdown && !rising)
        return SectionProfile::kMaximumDropIntoBreakdown;
    return SectionProfile::kMaximumJump;
}

struct SectionPosition
{
    std::size_t index;
    double fraction;
};

std::optional<SectionPosition> locate(const SongPlan& plan, int bar, double beat, double beatsPerBar) noexcept
{
    int first = 0;
    for (std::size_t index = 0; index < plan.sections.size(); ++index)
    {
        const int bars = plan.sections[index].bars;
        if (bar < first + bars)
        {
            const double position = (bar - first) * beatsPerBar + beat;
            return SectionPosition{index, std::clamp(position / (bars * beatsPerBar), 0.0, 1.0)};
        }
        first += bars;
    }
    return std::nullopt;
}

float interpolate(float start, float end, double fraction) noexcept
{
    return start + static_cast<float>(fraction) * (end - start);
}
}

SectionMatrix::SectionMatrix() noexcept
{
    for (int section = 0; section < kSectionTypeCount; ++section)
        for (int part = 0; part < kPartCount; ++part)
            cells[static_cast<std::size_t>(section)][static_cast<std::size_t>(part)] =
                SectionProfile::defaultActive(static_cast<SectionType>(section), static_cast<PartId>(part));
}

bool SectionMatrix::active(SectionType section, PartId part) const noexcept
{
    return cells[static_cast<std::size_t>(section)][indexOf(part)];
}

void SectionMatrix::set(SectionType section, PartId part, bool on) noexcept
{
    cells[static_cast<std::size_t>(section)][indexOf(part)] = on;
}

bool SectionMatrix::overrides(SectionType section, PartId part) const noexcept
{
    return active(section, part) != SectionProfile::defaultActive(section, part);
}

bool SectionMatrix::isDefault() const noexcept
{
    return *this == SectionMatrix{};
}

std::string SectionMatrix::toString() const
{
    std::string text;
    text.reserve(kCellCount);
    for (const auto& row : cells)
        for (const bool cell : row)
            text.push_back(cell ? kOnCell : kOffCell);
    return text;
}

std::optional<SectionMatrix> SectionMatrix::fromString(std::string_view text) noexcept
{
    SectionMatrix matrix;
    if (text.empty())
        return matrix;
    if (text.size() != kCellCount)
        return std::nullopt;
    for (std::size_t index = 0; index < kCellCount; ++index)
    {
        if (text[index] != kOnCell && text[index] != kOffCell)
            return std::nullopt;
        matrix.cells[index / kPartCount][index % kPartCount] = text[index] == kOnCell;
    }
    return matrix;
}

const SectionProfileRow& SectionProfile::row(SectionType section) noexcept
{
    return kRows[static_cast<std::size_t>(section)];
}

bool SectionProfile::defaultActive(SectionType section, PartId part) noexcept
{
    return row(section).parts[indexOf(part)] != PartPresence::Off;
}

bool SectionProfile::partActive(SectionType section, PartId part, int barInSection, int barsInSection,
                                const SectionMatrix* matrix) noexcept
{
    if (matrix != nullptr && matrix->overrides(section, part))
        return matrix->active(section, part);
    return presenceAllows(row(section).parts[indexOf(part)], barInSection, barsInSection);
}

GrooveLetter SectionProfile::grooveAt(SectionType section, int barInSection, int barsInSection) noexcept
{
    const auto& groove = row(section).groove;
    const bool byBars =
        groove.secondFromBarsBeforeEnd > 0 && barInSection >= barsInSection - groove.secondFromBarsBeforeEnd;
    const bool byFraction = barInSection >= static_cast<int>(std::ceil(groove.secondFromFraction * barsInSection));
    return byBars || byFraction ? groove.second : groove.first;
}

void SectionProfile::assignIntensities(std::vector<SongSection>& sections) noexcept
{
    for (std::size_t index = 0; index < sections.size(); ++index)
    {
        auto& section = sections[index];
        const auto& profile = row(section.type);
        section.intensityStart = profile.intensityStart;
        section.intensityEnd = profile.intensityEnd;
        if (index == 0)
            continue;
        const float previous = sections[index - 1].intensityEnd;
        const bool rising = section.intensityStart > previous;
        const float limit = jumpLimit(section.type, rising);
        section.intensityStart = std::clamp(section.intensityStart, previous - limit, previous + limit);
    }
}

float SectionProfile::intensityAt(const SongPlan& plan, int bar, double beat, double beatsPerBar) noexcept
{
    const auto position = locate(plan, bar, beat, beatsPerBar);
    if (!position)
        return plan.sections.size() == 0 ? 0.0f : plan.sections[plan.sections.size() - 1].intensityEnd;
    const auto& section = plan.sections[position->index];
    return interpolate(section.intensityStart, section.intensityEnd, position->fraction);
}

float SectionProfile::improvIntensityAt(const SongPlan& plan, int bar, double beat, double beatsPerBar) noexcept
{
    const auto position = locate(plan, bar, beat, beatsPerBar);
    if (!position || plan.sections[position->index].type != SectionType::Solo)
        return intensityAt(plan, bar, beat, beatsPerBar);
    const auto& section = plan.sections[position->index];
    const double curve = (IntensityArc::buildCurve(position->fraction) - IntensityArc::kBuildStart) /
                         (IntensityArc::kBuildPeak - IntensityArc::kBuildStart);
    return interpolate(section.intensityStart, section.intensityEnd, curve);
}
}
