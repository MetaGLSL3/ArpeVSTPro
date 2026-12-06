#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Core/Band/BassEngine.h"
#include "Core/Band/CompEngine.h"
#include "Core/Band/DrumEngine.h"
#include "Core/Harmony/ProgressionPlayer.h"
#include "Core/Harmony/VoiceLeader.h"
#include "Core/Improv/ImprovSettings.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Performance/Arpeggiator.h"
#include "Core/Song/BarContext.h"
#include "Core/Song/SectionProfile.h"
#include "Core/Song/SongPlan.h"
#include "Core/Song/TransitionPlanner.h"
#include "Core/Theory/KeyAnalyzer.h"

namespace arpe
{
struct SongEvent
{
    double ppq;
    float length;
    std::uint8_t pitch;
    std::uint8_t velocity;
    PartId part;
    std::uint8_t voice;
    bool humanizeExempt;
    float offsetMs;
    bool structural = false;

    friend bool operator==(const SongEvent&, const SongEvent&) = default;
};

struct SongRenderSettings
{
    VoicingSettings voicing{};
    ArpSettings arp{};
    BassSettings bass{};
    CompSettings comp{};
    DrumSettings drums{};
    ImprovSettings improv{};
    std::array<bool, kPartCount> enabled{true, true, true, true, true, true};
    SectionMatrix matrix{};
    float humanize = 0.0f;
    std::uint64_t seed = 1;
};

class SongRenderer
{
public:
    static constexpr int kMaxBarEvents = 1024;
    static constexpr std::uint8_t kVoiceVelocity = 90;
    static constexpr std::uint8_t kLightVoiceVelocity = 72;
    static constexpr std::uint8_t kDownbeatVelocity = 96;
    static constexpr float kDownbeatDrumLength = 0.25f;

    using BarEvents = FixedVector<SongEvent, kMaxBarEvents>;

    void prepare(const SongPlan& plan, const SongRenderSettings& settings);
    void invalidate() noexcept
    {
        cachedBar = kNoBar;
    }
    void planBar(const SongPlan& plan, const SongRenderSettings& settings, int bar, BarEvents& output) noexcept;
    const AttackMap& bassAttacks() const noexcept
    {
        return bassMap;
    }
    const AttackMap& compAttacks() const noexcept
    {
        return compMap;
    }

    static int entryBar(const BarContext& context, PartId part, const SectionMatrix& matrix) noexcept;

    template <typename Emit>
    void render(const SongPlan& plan, const SongRenderSettings& settings, double start, double end,
                Emit&& emit) noexcept
    {
        if (!(end > start) || plan.totalBars == 0)
            return;
        const double songLength = plan.meter.barStart(plan.totalBars);
        if (plan.end == SongEnd::Loop)
        {
            double cursor = start;
            while (cursor < end)
            {
                double wrapped = std::fmod(cursor, songLength);
                if (wrapped < 0.0)
                    wrapped += songLength;
                const double segment = std::min(end - cursor, songLength - wrapped);
                const double wrappedEnd = wrapped + segment;
                const double offset = cursor - wrapped;
                const auto first = std::max<std::int64_t>(0, plan.meter.barIndex(wrapped));
                const auto last =
                    std::min<std::int64_t>(plan.totalBars - 1, plan.meter.barIndex(std::nextafter(wrappedEnd, wrapped)));
                for (std::int64_t bar = first; bar <= last; ++bar)
                {
                    if (cachedBar != bar)
                    {
                        cache.clear();
                        planBar(plan, settings, static_cast<int>(bar), cache);
                        cachedBar = static_cast<int>(bar);
                    }
                    for (const SongEvent& event : cache)
                        if (event.ppq >= wrapped && event.ppq < wrappedEnd)
                        {
                            SongEvent shifted = event;
                            shifted.ppq += offset;
                            if (shifted.ppq >= start && shifted.ppq < end)
                                emit(shifted);
                        }
                }
                cursor += segment;
            }
            return;
        }
        if (plan.end == SongEnd::Stop && start >= songLength)
            return;
        if (plan.end == SongEnd::HoldLastChord && start >= songLength)
        {
            const int lastBar = plan.totalBars - 1;
            if (cachedBar != lastBar)
            {
                cache.clear();
                planBar(plan, settings, lastBar, cache);
                cachedBar = lastBar;
            }
            for (const SongEvent& event : cache)
                if (event.part == PartId::Voices || event.part == PartId::Comp || event.part == PartId::Bass)
                {
                    SongEvent held = event;
                    held.ppq = start;
                    held.length = static_cast<float>(end - start);
                    emit(held);
                }
            return;
        }
        const auto first = std::max<std::int64_t>(0, plan.meter.barIndex(start));
        const auto last = std::min<std::int64_t>(plan.totalBars - 1, plan.meter.barIndex(std::nextafter(end, start)));
        for (std::int64_t bar = first; bar <= last; ++bar)
        {
            if (cachedBar != bar)
            {
                cache.clear();
                planBar(plan, settings, static_cast<int>(bar), cache);
                cachedBar = static_cast<int>(bar);
            }
            const auto from = std::lower_bound(cache.begin(), cache.end(), start,
                                               [](const SongEvent& event, double ppq) { return event.ppq < ppq; });
            for (auto it = from; it != cache.end() && it->ppq < end; ++it)
                emit(*it);
        }
    }

private:
    static constexpr int kNoBar = -1;

    struct BarFrame
    {
        const SongPlan& plan;
        const SongRenderSettings& settings;
        const BarContext& context;
        TransitionWindow window;
        double barStart;
        double beatsPerBar;
    };

    bool partPlays(const BarFrame& frame, PartId part) const noexcept;
    bool isChangeBeat(const BarFrame& frame, double beatInBar) const noexcept;
    const Voicing& voicingAt(const BarFrame& frame, double ppq) const noexcept;
    void add(const BarFrame& frame, SongEvent event, BarEvents& output) const noexcept;
    void buildLocalProgression(const BarFrame& frame) noexcept;
    void planVoices(const BarFrame& frame, BarEvents& output) const noexcept;
    void planBass(const BarFrame& frame, BarEvents& output) noexcept;
    void planComp(const BarFrame& frame, BarEvents& output) noexcept;
    void planDrums(const BarFrame& frame, BarEvents& output) const noexcept;
    void planArp(const BarFrame& frame, BarEvents& output) const noexcept;
    void planImprov(const BarFrame& frame, BarEvents& output) const noexcept;
    void anchorEntries(const BarFrame& frame, BarEvents& output) const noexcept;
    void humanize(const BarFrame& frame, BarEvents& output) const noexcept;

    std::vector<Voicing> voicings;
    AnalyzedProgression local{};
    std::uint32_t localRevision = 0;
    CompEngine comp;
    AttackMap bassMap;
    AttackMap compMap;
    BarEvents cache;
    int cachedBar = kNoBar;
};
}
