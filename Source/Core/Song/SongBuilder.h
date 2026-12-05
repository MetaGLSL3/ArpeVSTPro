#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Core/Song/SongPlan.h"
#include "Core/Song/SongSettings.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct SongInputs
{
    SongSettings settings{};
    double bpm = 120.0;
    Meter meter{};
    std::string progression;
    bool modulation = false;
};

struct SectionLimits
{
    int minimum;
    int maximum;
};

class SongBuilder
{
public:
    static constexpr int kFitStep = 2;
    static constexpr int kBluesChorusBars = 12;

    static SectionLimits limitsOf(SectionType type) noexcept;
    static SectionType typeOfName(std::string_view name) noexcept;
    static int barsOfSeconds(double seconds, double bpm, const Meter& meter) noexcept;
    static int targetBars(const SongSettings& settings, double bpm, const Meter& meter) noexcept;

    static std::vector<SongSection> sequence(const SongSettings& settings,
                                             const std::vector<std::string>& customForm = {});
    static FitStatus fit(std::vector<SongSection>& sections, int target, SongForm form);
    static int totalBars(const std::vector<SongSection>& sections) noexcept;

    static void build(const SongInputs& inputs, SongPlan& plan);
};
}
