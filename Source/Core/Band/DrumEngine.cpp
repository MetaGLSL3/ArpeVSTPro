#include "Core/Band/DrumEngine.h"

#include <algorithm>
#include <array>

#include "Core/Random.h"

namespace arpe
{
namespace
{
constexpr std::uint64_t kFillStream = 0x46494c4c;
constexpr float kThresholdEpsilon = 1.0e-4f;
constexpr float kLongFillComplexity = 0.5f;
constexpr float kFillRestChance = 0.35f;
constexpr int kShortFillQuarters = 1;
constexpr int kFillVariation = 2;
constexpr int kLongFillQuarters = 2;
constexpr int kFillFirstVelocity = 80;
constexpr int kFillVelocityRise = 32;
constexpr std::array<std::uint8_t, 5> kFillVoices{GmDrum::kSnare, GmDrum::kHighTom, GmDrum::kLowMidTom,
                                                  GmDrum::kLowTom, GmDrum::kHighFloorTom};

double tickToBeats(int tick) noexcept
{
    return static_cast<double>(tick) / static_cast<double>(GrooveLibrary::kTicksPerQuarter);
}

int fillTicks(const DrumSettings& settings) noexcept
{
    const int quarters = settings.complexity + kThresholdEpsilon >= kLongFillComplexity ? kLongFillQuarters
                                                                                          : kShortFillQuarters;
    return std::min(quarters * GrooveLibrary::kTicksPerQuarter, GrooveLibrary::ticksPerBar(settings.meter) / 2);
}
}

bool DrumEngine::isFillBar(const DrumSettings& settings, std::int64_t bar) noexcept
{
    return settings.fillBars > 0 && bar >= 0 && (bar + 1) % settings.fillBars == 0;
}

bool DrumEngine::followsFill(const DrumSettings& settings, std::int64_t bar) noexcept
{
    return settings.fillBars > 0 && bar > 0 && bar % settings.fillBars == 0;
}

double DrumEngine::fillStart(const DrumSettings& settings) noexcept
{
    return tickToBeats(GrooveLibrary::ticksPerBar(settings.meter) - fillTicks(settings));
}

void DrumEngine::planBar(const DrumSettings& settings, std::int64_t bar, DrumBar& output) noexcept
{
    GrooveBar groove;
    GrooveLibrary::bar(GrooveLibrary::resolve(settings.groove, settings.followed), settings.meter, groove);
    const double start = settings.meter.barStart(bar);
    const int barTicks = GrooveLibrary::ticksPerBar(settings.meter);
    const bool fill = isFillBar(settings, bar);
    const int fillFrom = fill ? barTicks - fillTicks(settings) : barTicks;

    if (followsFill(settings, bar))
        output.push_back({start, kHitLength, GmDrum::kCrash, kCrashVelocity});

    for (const GrooveHit& hit : groove)
    {
        if (hit.tick >= fillFrom || settings.complexity + kThresholdEpsilon < hit.threshold)
            continue;
        output.push_back({start + tickToBeats(hit.tick), kHitLength, hit.note, hit.velocity});
    }

    if (!fill)
        return;

    Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(bar), kFillStream)};
    const int steps = (barTicks - fillFrom) / GrooveLibrary::kTicksPerSixteenth;
    for (int step = 0; step < steps; ++step)
    {
        if (step > 0 && step + 1 < steps && random.nextFloat() < kFillRestChance * (1.0f - settings.complexity))
            continue;
        const int descent = step * static_cast<int>(kFillVoices.size()) / std::max(1, steps);
        const int voice = std::clamp(descent + random.nextInt(kFillVariation) - (step == 0 ? 0 : 1), 0,
                                     static_cast<int>(kFillVoices.size()) - 1);
        const int velocity = kFillFirstVelocity + kFillVelocityRise * step / std::max(1, steps);
        const int tick = fillFrom + step * GrooveLibrary::kTicksPerSixteenth;
        output.push_back({start + tickToBeats(tick), kHitLength, kFillVoices[static_cast<std::size_t>(voice)],
                          static_cast<std::uint8_t>(velocity)});
    }
    output.push_back({start + tickToBeats(fillFrom), kHitLength, GmDrum::kKick, kCrashVelocity});
}
}
