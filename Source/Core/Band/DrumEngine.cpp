#include "Core/Band/DrumEngine.h"

#include <algorithm>
#include <array>

#include "Core/Band/DrumDynamics.h"
#include "Core/Band/FillPlanner.h"
#include "Core/Band/GrooveLibrary2.h"
#include "Core/Random.h"
#include "Core/Song/SectionProfile.h"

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

namespace
{
void legacyPlanBar(const DrumSettings& settings, std::int64_t bar, DrumBar& output) noexcept
{
    GrooveBar groove;
    GrooveLibrary::bar(GrooveLibrary::resolve(settings.groove, settings.followed), settings.meter, groove);
    const double start = settings.meter.barStart(bar);
    const int barTicks = GrooveLibrary::ticksPerBar(settings.meter);
    const bool fill = DrumEngine::isFillBar(settings, bar);
    const int fillFrom = fill ? barTicks - fillTicks(settings) : barTicks;

    if (DrumEngine::followsFill(settings, bar))
        output.push_back({start, DrumEngine::kHitLength, GmDrum::kCrash, DrumEngine::kCrashVelocity});

    for (const GrooveHit& hit : groove)
    {
        if (hit.tick >= fillFrom || settings.complexity + kThresholdEpsilon < hit.threshold)
            continue;
        output.push_back({start + tickToBeats(hit.tick), DrumEngine::kHitLength, hit.note, hit.velocity});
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
        output.push_back({start + tickToBeats(tick), DrumEngine::kHitLength,
                          kFillVoices[static_cast<std::size_t>(voice)], static_cast<std::uint8_t>(velocity)});
    }
    output.push_back(
        {start + tickToBeats(fillFrom), DrumEngine::kHitLength, GmDrum::kKick, DrumEngine::kCrashVelocity});
}

constexpr std::uint8_t kNormalHitVelocity = 92;
constexpr std::int64_t kPhraseBars = GrooveLibrary2::kPhraseBars;

double kitTickToBeats(int tick) noexcept
{
    return static_cast<double>(tick) / static_cast<double>(GrooveLibrary2::kTicksPerQuarter);
}

bool isKick(std::uint8_t note) noexcept
{
    return note == GmDrum::kKick || note == GmDrum::kAcousticKick;
}

KitHit hitOf(int tick, std::uint8_t note, std::uint8_t velocity, bool anchor) noexcept
{
    KitHit hit;
    hit.tick = tick;
    hit.note = note;
    hit.velocity = velocity;
    hit.limb = DrumKit::limbOf(note);
    hit.anchor = anchor;
    hit.lengthTicks = DrumKit::kDefaultLengthTicks;
    return hit;
}

bool hasNoteAt(const KitBar& kit, int tick, bool (*predicate)(std::uint8_t)) noexcept
{
    for (const auto& hit : kit)
        if (hit.tick == tick && predicate(hit.note))
            return true;
    return false;
}

template <typename Keep>
void filter(KitBar& kit, Keep&& keep) noexcept
{
    KitBar kept;
    for (const auto& hit : kit)
        if (keep(hit))
            kept.push_back(hit);
    kit = kept;
}

float effectiveComplexity(const DrumSettings& settings, const BarContext& context) noexcept
{
    float complexity =
        settings.complexity + (context.intensityStart - SectionProfile::kHalfway) * DrumEngine::kIntensityComplexity;
    if (SectionProfile::row(context.sectionType).drums == DrumFeel::ThinOut && context.barsInSection > 0)
        complexity *= 1.0f - static_cast<float>(context.barInSection) / static_cast<float>(context.barsInSection);
    return std::clamp(complexity, 0.0f, 1.0f);
}

bool kicksAllowed(const BarContext& context) noexcept
{
    const auto feel = SectionProfile::row(context.sectionType).drums;
    if (feel != DrumFeel::HatOrRimKickHalfway)
        return true;
    return context.barInSection >= context.barsInSection / 2;
}

void applySectionFeel(const BarContext& context, int barTicks, KitBar& kit) noexcept
{
    switch (SectionProfile::row(context.sectionType).drums)
    {
    case DrumFeel::HatOrRimKickHalfway:
    {
        const bool kicks = kicksAllowed(context);
        filter(kit, [&](const KitHit& hit) {
            return DrumKit::isTimekeeper(hit.note) || DrumKit::isSnareFamily(hit.note) || (kicks && isKick(hit.note));
        });
        for (auto& hit : kit)
            if (DrumKit::isSnareFamily(hit.note))
                hit.note = GmDrum::kSideStick;
        break;
    }
    case DrumFeel::KickOrRim:
        filter(kit, [](const KitHit& hit) { return isKick(hit.note) || DrumKit::isSnareFamily(hit.note); });
        for (auto& hit : kit)
            if (DrumKit::isSnareFamily(hit.note))
                hit.note = GmDrum::kSideStick;
        break;
    case DrumFeel::HalfTime:
    {
        const int middle = barTicks / 2;
        filter(kit, [&](const KitHit& hit) { return !DrumKit::isSnareFamily(hit.note) || hit.tick == middle; });
        if (!hasNoteAt(kit, middle, DrumKit::isSnareFamily))
            kit.push_back(hitOf(middle, GmDrum::kSnare, kNormalHitVelocity, false));
        break;
    }
    case DrumFeel::Normal:
    case DrumFeel::SnareBuild:
    case DrumFeel::ThinOut:
        break;
    }
}

void addFlams(const DrumSettings& settings, KitBar& kit) noexcept
{
    const std::size_t count = kit.size();
    for (std::size_t index = 0; index < count; ++index)
        if (kit[index].flam)
            DrumDynamics::addFlam(kit, index, settings.bpm);
    DrumKit::sortByTick(kit);
}

constexpr float kCoreThresholdLimit = 0.3f;
constexpr int kAnticipationTicks = GrooveLibrary2::kTicksPerEighth;
constexpr float kStrongBeatWeight = 0.9f;
constexpr float kAccentIntensity = 0.6f;
constexpr float kDoubleKickComplexity = 0.75f;
constexpr std::uint64_t kLockStream = 0x4c4f434b;
constexpr int kMaxMidiVelocity = 127;
constexpr double kSoloVelocityScale = 0.85;
constexpr double kPreChorusVelocityStart = 0.55;
constexpr double kPreChorusVelocityEnd = 0.80;

float scaledThreshold(float threshold, float amount, float neutral) noexcept
{
    return threshold * (1.0f - amount) / (1.0f - neutral);
}

void scaleLayers(const DrumSettings& settings, const GrooveBar2& source, GrooveBar2& output) noexcept
{
    for (auto hit : source)
    {
        if ((hit.flags & GrooveFlag::kGhost) != 0)
            hit.threshold = scaledThreshold(hit.threshold, settings.ghost, DrumSettings::kDefaultGhost);
        else if ((hit.flags & GrooveFlag::kOpenHat) != 0)
            hit.threshold = scaledThreshold(hit.threshold, settings.openHat, DrumSettings::kDefaultOpenHat);
        output.push_back(hit);
    }
}

bool lockDraw(const DrumSettings& settings, std::int64_t bar, int tick) noexcept
{
    Random random{Random::mix(settings.seed ^ kLockStream, static_cast<std::uint64_t>(bar),
                              static_cast<std::uint64_t>(tick))};
    return random.nextFloat() < settings.lockBass;
}

bool isEighth(int tick) noexcept
{
    return tick % GrooveLibrary2::kTicksPerEighth == 0;
}

void lockToBass(const DrumSettings& settings, const AttackMap& bass, std::int64_t bar, int barTicks,
                KitBar& kit) noexcept
{
    filter(kit, [&](const KitHit& hit) {
        if (!isKick(hit.note) || hit.core || hit.anchor || hit.tick == 0 || !isEighth(hit.tick) || bass.has(hit.tick))
            return true;
        return !lockDraw(settings, bar, hit.tick);
    });
    for (int tick = 0; tick < barTicks; tick += GrooveLibrary2::kTicksPerEighth)
        if (bass.has(tick) && !hasNoteAt(kit, tick, [](std::uint8_t note) { return isKick(note); }) &&
            lockDraw(settings, bar, tick))
        {
            auto kick = hitOf(tick, GmDrum::kKick, kNormalHitVelocity, false);
            kick.core = false;
            kit.push_back(kick);
        }
}

void limitKickDoubles(float complexity, KitBar& kit) noexcept
{
    if (complexity + kThresholdEpsilon >= kDoubleKickComplexity)
        return;
    DrumKit::sortByTick(kit);
    int lastKick = -GrooveLibrary2::kTicksPerEighth;
    filter(kit, [&](const KitHit& hit) {
        if (!isKick(hit.note))
            return true;
        const bool close = hit.tick - lastKick < GrooveLibrary2::kTicksPerEighth;
        if (close && !hit.anchor)
            return false;
        lastKick = hit.tick;
        return true;
    });
}

bool changesAtBarEnd(const BarContext& context) noexcept
{
    return !(context.chord == context.nextChord);
}

void addChordAccents(const DrumSettings& settings, const BarContext& context, std::int64_t bar, int barTicks,
                     KitBar& kit) noexcept
{
    const double start = settings.meter.barStart(bar);
    const bool solo = context.sectionType == SectionType::Solo;
    for (const auto& change : context.chordChanges)
    {
        const int tick = AttackMap::tickOf(change.beat);
        if (tick <= 0 || tick >= barTicks || context.intensityStart + kThresholdEpsilon < kAccentIntensity)
            continue;
        if (solo)
        {
            filter(kit, [&](const KitHit& hit) { return hit.tick != tick || !DrumKit::isTimekeeper(hit.note); });
            kit.push_back(hitOf(tick, GmDrum::kRideBell, kNormalHitVelocity, false));
        }
        if (settings.meter.metricWeight(start + change.beat) + kThresholdEpsilon < kStrongBeatWeight)
            continue;
        if (!solo)
            kit.push_back(hitOf(tick, GmDrum::kCrash, DrumEngine::kCrashVelocity, true));
        if (!hasNoteAt(kit, tick, [](std::uint8_t note) { return isKick(note); }))
            kit.push_back(hitOf(tick, GmDrum::kKick, kNormalHitVelocity, true));
    }
}

void addAnticipation(const BarContext& context, const DrumAttackMaps& maps, int barTicks, KitBar& kit) noexcept
{
    const int tick = barTicks - kAnticipationTicks;
    const bool bassAttack = maps.bass != nullptr && maps.bass->has(tick);
    const bool compAttack = maps.comp != nullptr && maps.comp->has(tick);
    const bool attack = bassAttack || compAttack;
    if (attack && changesAtBarEnd(context) && !hasNoteAt(kit, tick, [](std::uint8_t note) { return isKick(note); }))
        kit.push_back(hitOf(tick, GmDrum::kKick, kNormalHitVelocity, true));
}

int sectionScaled(const BarContext& context, double fraction, int velocity) noexcept
{
    double scale = 1.0;
    if (context.sectionType == SectionType::Solo)
        scale = kSoloVelocityScale;
    else if (context.sectionType == SectionType::PreChorus && context.barsInSection > 0)
    {
        const double progress = (context.barInSection + fraction) / context.barsInSection;
        scale = (kPreChorusVelocityStart + (kPreChorusVelocityEnd - kPreChorusVelocityStart) * progress) /
                kPreChorusVelocityEnd;
    }
    return std::clamp(static_cast<int>(std::lround(velocity * scale)), 1, kMaxMidiVelocity);
}

bool isLastBarOfSong(const BarContext& context) noexcept
{
    return context.sectionType == SectionType::Outro && context.isLastBarOfSong;
}

FillKind fillFor(const DrumSettings& settings, const BarContext& context, std::int64_t bar) noexcept
{
    if (context.sectionType == SectionType::Solo && context.transitionBarsLeft > 1)
        return FillKind::None;
    return FillPlanner::kindOf(context, settings.fillStyle, settings.seed, bar);
}
}

void DrumEngine::planBar(const DrumSettings& settings, std::int64_t bar, DrumBar& output) noexcept
{
    planBar(settings, BarContext{}, DrumAttackMaps{}, bar, output);
}

void DrumEngine::planBar(const DrumSettings& settings, const BarContext& context, const DrumAttackMaps& maps,
                         std::int64_t bar, DrumBar& output) noexcept
{
    if (!context.active || !settings.songAware)
    {
        legacyPlanBar(settings, bar, output);
        return;
    }
    KitBar kit;
    planKit(settings, context, maps, bar, kit);
    toNotes(settings, context, bar, kit, output);
}

bool DrumEngine::planKit(const DrumSettings& settings, const BarContext& context, const DrumAttackMaps& maps,
                         std::int64_t bar, KitBar& output) noexcept
{
    output.clear();
    const int barTicks = GrooveLibrary2::ticksPerBar(settings.meter);
    const bool sectionStart = context.barInSection == 0 && context.sectionIndex > 0;
    if (isLastBarOfSong(context))
    {
        output.push_back(hitOf(0, GmDrum::kKick, kCrashVelocity, true));
        output.push_back(hitOf(0, GmDrum::kCrash, kCrashVelocity, true));
        DrumKit::assignLimbs(output);
        return false;
    }
    const float complexity = effectiveComplexity(settings, context);
    const SelectionRequest request{context.sectionType, context.barInSection, context.barsInSection, bar, complexity,
                                   settings.variation, settings.seed};
    GrooveSelection selection = GrooveLibrary2::select(request);
    const bool lastBar = context.barInSection + 1 == context.barsInSection;
    if (context.sectionType == SectionType::Solo && selection.base == GrooveTemplate::D && !lastBar)
        selection = {GrooveTemplate::A, 0};
    const DrumGroove groove = GrooveLibrary2::resolve(settings.groove, settings.followed);
    GrooveBar2 pattern;
    GrooveBar2 layered;
    GrooveBar2 active;
    GrooveLibrary2::selected(groove, settings.meter, selection, static_cast<int>(bar % kPhraseBars), pattern);
    scaleLayers(settings, pattern, layered);
    GrooveLibrary2::enabled(layered, complexity, active);
    GrooveLibrary2::toKit(active, output);
    applySectionFeel(context, barTicks, output);

    const bool kicks = kicksAllowed(context);
    for (const auto& change : context.chordChanges)
    {
        const int tick = AttackMap::tickOf(change.beat);
        if (tick <= 0 || tick >= barTicks || !kicks)
            continue;
        if (!hasNoteAt(output, tick, [](std::uint8_t note) { return isKick(note); }))
            output.push_back(hitOf(tick, GmDrum::kKick, kNormalHitVelocity, true));
    }
    if (kicks)
    {
        addChordAccents(settings, context, bar, barTicks, output);
        addAnticipation(context, maps, barTicks, output);
        if (maps.bass != nullptr)
            lockToBass(settings, *maps.bass, bar, barTicks, output);
        limitKickDoubles(complexity, output);
    }

    if (maps.comp != nullptr)
        filter(output, [&](const KitHit& hit) {
            return DrumDynamics::classOf(hit.velocity) != VelocityClass::Ghost || !maps.comp->has(hit.tick) ||
                   hit.tick % GrooveLibrary2::kTicksPerQuarter == 0;
        });

    const FillKind kind = fillFor(settings, context, bar);
    FillPlanner::apply(kind, context, barTicks, output);
    const bool fill = FillPlanner::isFill(kind);

    if (sectionStart)
    {
        output.push_back(hitOf(0, GmDrum::kCrash, kCrashVelocity, true));
        if (!hasNoteAt(output, 0, [](std::uint8_t note) { return isKick(note); }))
            output.push_back(hitOf(0, GmDrum::kKick, kNormalHitVelocity, true));
    }

    for (auto& hit : output)
    {
        const bool onChange = std::any_of(context.chordChanges.begin(), context.chordChanges.end(),
                                          [&](const BarChordChange& change) {
                                              return AttackMap::tickOf(change.beat) == hit.tick;
                                          });
        if (isKick(hit.note) && (hit.tick == 0 || onChange))
            hit.anchor = true;
        if (hit.note == GmDrum::kCrash && hit.tick == 0)
            hit.anchor = true;
    }

    DrumKit::assignLimbs(output);
    DrumKit::repair(output);
    DrumKit::closeHats(output, barTicks, fill);
    DrumKit::repair(output);
    addFlams(settings, output);
    return fill;
}

void DrumEngine::toNotes(const DrumSettings& settings, const BarContext& context, std::int64_t bar, const KitBar& kit,
                         DrumBar& output) noexcept
{
    const double start = settings.meter.barStart(bar);
    const int barTicks = std::max(1, GrooveLibrary2::ticksPerBar(settings.meter));
    const bool sectionStart = context.barInSection == 0 && context.sectionIndex > 0;
    for (const auto& hit : kit)
    {
        const double beats = kitTickToBeats(hit.tick);
        const double fraction = static_cast<double>(hit.tick) / barTicks;
        const float intensity = context.intensityStart +
                                static_cast<float>(fraction) * (context.intensityEnd - context.intensityStart);
        const bool crashOpening = sectionStart && hit.tick == 0 && DrumKit::isCymbalAccent(hit.note);
        const auto type = crashOpening ? VelocityClass::SectionCrash : DrumDynamics::classOf(hit.velocity);
        const int shaped = DrumDynamics::velocity(type, settings.meter.metricWeight(start + beats), intensity,
                                                  settings.seed, bar, hit.tick, hit.limb, settings.humanize);
        const int velocity = hit.literal ? hit.velocity : sectionScaled(context, fraction, shaped);
        const double swing = hit.anchor ? 0.0 : DrumDynamics::swingBeats(hit.note, hit.tick, settings.swing);
        const double offset = hit.anchor ? 0.0
                                         : DrumDynamics::timingOffsetMs(hit.note, hit.limb, hit.tick, settings.seed,
                                                                        bar, settings.feelMs, settings.humanize);
        const float length = hit.note == GmDrum::kOpenHat && hit.lengthTicks > 0
                                 ? static_cast<float>(kitTickToBeats(hit.lengthTicks))
                                 : kHitLength;
        output.push_back({start + beats + swing, length, hit.note, static_cast<std::uint8_t>(velocity),
                          static_cast<float>(offset), hit.anchor});
    }
}
}
