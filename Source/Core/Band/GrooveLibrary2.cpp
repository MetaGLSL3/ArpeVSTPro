#include "Core/Band/GrooveLibrary2.h"

#include <algorithm>
#include <array>
#include <initializer_list>

#include "Core/Random.h"
#include "Core/Song/SectionProfile.h"

namespace arpe
{
namespace
{
using namespace GmDrum;

constexpr float kThresholdEpsilon = 1.0e-4f;
constexpr float kCoreThresholdLimit = 0.3f;
constexpr std::uint8_t kGhostVelocity = 30;
constexpr std::uint8_t kSoftVelocity = 55;
constexpr std::uint8_t kMediumVelocity = 72;
constexpr std::uint8_t kNormalVelocity = 92;
constexpr std::uint8_t kBeatHatVelocity = 100;
constexpr std::uint8_t kAccentVelocity = 112;
constexpr std::uint8_t kOffbeatHatVelocity = 64;
constexpr std::uint8_t kPopBeatHatVelocity = 78;
constexpr int kGhostCeiling = 44;
constexpr int kAccentFloor = 100;
constexpr float kSixteenthLayer = 0.25f;
constexpr float kGhostLayer = 0.5f;
constexpr float kOrnamentLayer = 0.75f;
constexpr float kFeatherLayer = 0.6f;
constexpr int kFillQuarters = 1;
constexpr int kFillSteps = 4;
constexpr std::uint64_t kSelectStream = 0x47524f4f;
constexpr int kVariationKinds = 4;
constexpr int kMinimumToggleTick = GrooveLibrary2::kTicksPerEighth;
constexpr int kDefaultBarTicks = 192;

using Ticks = std::initializer_list<int>;

std::uint8_t flagsOf(std::uint8_t note, std::uint8_t velocity) noexcept
{
    std::uint8_t flags = 0;
    if (velocity <= kGhostCeiling)
        flags |= GrooveFlag::kGhost;
    if (velocity >= kAccentFloor)
        flags |= GrooveFlag::kAccent;
    if (note == kOpenHat)
        flags |= GrooveFlag::kOpenHat;
    if (note == kSideStick)
        flags |= GrooveFlag::kRim;
    return flags;
}

void put(GrooveBar2& output, int tick, std::uint8_t note, std::uint8_t velocity, float threshold = 0.0f,
         std::uint8_t extraFlags = 0) noexcept
{
    GrooveHit2 hit;
    hit.tick = static_cast<std::int16_t>(tick);
    hit.note = note;
    hit.velocity = velocity;
    hit.threshold = threshold;
    hit.limb = DrumKit::limbOf(note);
    hit.flags = static_cast<std::uint8_t>(flagsOf(note, velocity) | extraFlags);
    output.push_back(hit);
}

void putAll(GrooveBar2& output, Ticks ticks, std::uint8_t note, std::uint8_t velocity, float threshold = 0.0f) noexcept
{
    for (const int tick : ticks)
        put(output, tick, note, velocity, threshold);
}

void hatsEvery(GrooveBar2& output, int step, std::uint8_t note, std::uint8_t onBeat, std::uint8_t offBeat,
               float offThreshold) noexcept
{
    for (int tick = 0; tick < kDefaultBarTicks; tick += step)
    {
        const bool beat = tick % GrooveLibrary2::kTicksPerQuarter == 0;
        put(output, tick, note, beat ? onBeat : offBeat, beat ? 0.0f : offThreshold);
    }
}

void fromLegacy(DrumGroove groove, const Meter& meter, GrooveBar2& output) noexcept
{
    GrooveBar legacy;
    GrooveLibrary::bar(groove, meter, legacy);
    for (const auto& hit : legacy)
        put(output, hit.tick * GrooveLibrary2::kLegacyScale, hit.note, hit.velocity, hit.threshold);
}

bool fixture(DrumGroove groove, int barInPhrase, GrooveBar2& output) noexcept
{
    switch (groove)
    {
    case DrumGroove::Pop:
        putAll(output, {0, 72, 96}, kKick, kNormalVelocity);
        putAll(output, {48, 144}, kSnare, kAccentVelocity);
        for (int tick = 0; tick < kDefaultBarTicks; tick += GrooveLibrary2::kTicksPerEighth)
            put(output, tick, kClosedHat,
                tick % GrooveLibrary2::kTicksPerQuarter == 0 ? kPopBeatHatVelocity : kOffbeatHatVelocity);
        return true;
    case DrumGroove::Rock:
        putAll(output, {0, 96, 120}, kKick, kNormalVelocity);
        putAll(output, {48, 144}, kSnare, kAccentVelocity);
        hatsEvery(output, GrooveLibrary2::kTicksPerEighth, kClosedHat, kNormalVelocity, kNormalVelocity, 0.0f);
        return true;
    case DrumGroove::Funk:
        putAll(output, {0, 60, 108}, kKick, kNormalVelocity);
        putAll(output, {48, 144}, kSnare, kAccentVelocity);
        putAll(output, {36, 60, 132, 156}, kSnare, kGhostVelocity, kGhostLayer);
        hatsEvery(output, GrooveLibrary2::kTicksPerSixteenth, kClosedHat, kBeatHatVelocity, kSoftVelocity,
                  kSixteenthLayer);
        return true;
    case DrumGroove::Swing:
        putAll(output, {0, 48, 80, 96, 144, 176}, kRide, kNormalVelocity);
        putAll(output, {48, 144}, kPedalHat, kMediumVelocity);
        putAll(output, {0, 48, 96, 144}, kKick, kGhostVelocity, kFeatherLayer);
        return true;
    case DrumGroove::Bossa:
        if (barInPhrase % 2 == 0)
            putAll(output, {0, 72, 120, 168}, kSideStick, kMediumVelocity);
        else
            putAll(output, {24, 96, 144}, kSideStick, kMediumVelocity);
        putAll(output, {0, 72, 96, 168}, kKick, kNormalVelocity);
        hatsEvery(output, GrooveLibrary2::kTicksPerEighth, kClosedHat, kMediumVelocity, kMediumVelocity, 0.0f);
        return true;
    case DrumGroove::HalfTime:
        putAll(output, {0}, kKick, kNormalVelocity);
        putAll(output, {96}, kSnare, kAccentVelocity);
        hatsEvery(output, GrooveLibrary2::kTicksPerEighth, kClosedHat, kNormalVelocity, kNormalVelocity, 0.0f);
        return true;
    case DrumGroove::JazzBrushes:
    case DrumGroove::Samba:
    case DrumGroove::Shuffle:
    case DrumGroove::Ballad:
    case DrumGroove::LoFi:
    case DrumGroove::AmbientPulse:
    case DrumGroove::FollowStyle:
        break;
    }
    return false;
}

void buildA(DrumGroove groove, const Meter& meter, int barInPhrase, GrooveBar2& output) noexcept
{
    if (groove == DrumGroove::FollowStyle)
        groove = DrumGroove::AmbientPulse;
    if (meter.kind() == MeterKind::FourFour && fixture(groove, barInPhrase, output))
        return;
    fromLegacy(groove, meter, output);
}

bool isBeatPulse(const GrooveHit2& hit) noexcept
{
    return hit.note == kClosedHat || hit.note == kShaker || hit.note == kCabasa;
}

bool rightHandAt(const GrooveBar2& bar, int tick) noexcept
{
    return std::any_of(bar.begin(), bar.end(), [&](const GrooveHit2& hit) {
        return hit.tick == tick && hit.limb == DrumLimb::RightHand && hit.threshold <= 0.0f;
    });
}

void lift(const GrooveBar2& base, int barTicks, GrooveBar2& output) noexcept
{
    const bool hatBased =
        std::any_of(base.begin(), base.end(), [](const GrooveHit2& hit) { return hit.note == kClosedHat; });
    const int middle = barTicks / 2 / GrooveLibrary2::kTicksPerQuarter * GrooveLibrary2::kTicksPerQuarter;
    bool closedHatOnLastEighth = false;
    for (const auto& source : base)
    {
        GrooveHit2 hit = source;
        const bool onBeat = hit.tick % GrooveLibrary2::kTicksPerQuarter == 0;
        closedHatOnLastEighth =
            closedHatOnLastEighth || (hit.note == kClosedHat && hit.tick == barTicks - GrooveLibrary2::kTicksPerEighth);
        const bool pulse = hit.note == kRide || hit.note == kShaker || hit.note == kCabasa;
        if (hit.note == kClosedHat && onBeat)
            hit.note = kRide;
        else if (!hatBased && pulse && (hit.tick == 0 || hit.tick == middle) && hit.threshold <= 0.0f)
        {
            hit.note = kRideBell;
            hit.velocity = kBeatHatVelocity;
        }
        hit.limb = DrumKit::limbOf(hit.note);
        if (DrumKit::isSnareFamily(hit.note) && !(hit.flags & GrooveFlag::kGhost))
            hit.velocity = std::max(hit.velocity, kAccentVelocity);
        hit.flags = flagsOf(hit.note, hit.velocity);
        output.push_back(hit);
    }
    if (!hatBased)
        for (const int tick : {0, middle})
            if (!rightHandAt(output, tick))
                put(output, tick, kRideBell, kBeatHatVelocity);
    if (closedHatOnLastEighth)
        put(output, barTicks - GrooveLibrary2::kTicksPerEighth, kOpenHat, kBeatHatVelocity, kOrnamentLayer);
}

void sparse(const GrooveBar2& base, int barTicks, GrooveBar2& output) noexcept
{
    for (const auto& source : base)
    {
        const bool onBeat = source.tick % GrooveLibrary2::kTicksPerQuarter == 0;
        const bool pulse = isBeatPulse(source) || source.note == kRide || source.note == kPedalHat;
        if (pulse && onBeat && source.threshold <= 0.0f)
        {
            GrooveHit2 hit = source;
            hit.velocity = std::min(hit.velocity, kMediumVelocity);
            hit.flags = flagsOf(hit.note, hit.velocity);
            output.push_back(hit);
        }
    }
    put(output, 0, kKick, kNormalVelocity);
    const int middle = barTicks / 2 / GrooveLibrary2::kTicksPerQuarter * GrooveLibrary2::kTicksPerQuarter;
    put(output, middle, kSideStick, kMediumVelocity);
}

void preFill(const GrooveBar2& base, int barTicks, GrooveBar2& output) noexcept
{
    const int fillStart = barTicks - kFillQuarters * GrooveLibrary2::kTicksPerQuarter;
    for (const auto& source : base)
        if (source.tick < fillStart)
            output.push_back(source);
    put(output, fillStart, kKick, kNormalVelocity);
    const std::array<std::uint8_t, kFillSteps> velocities{72, 80, 92, 104};
    for (int step = 0; step < kFillSteps; ++step)
        put(output, fillStart + step * GrooveLibrary2::kTicksPerSixteenth, kSnare,
            velocities[static_cast<std::size_t>(step)], 0.0f,
            step + 1 == kFillSteps ? GrooveFlag::kFlam : std::uint8_t{0});
}

struct Toggle
{
    int tick;
    std::uint8_t note;
    std::uint8_t velocity;
    float threshold;
};

constexpr std::array<int, kVariationKinds> kStraightSixteenthsBeforeEnd{2, 6, 3, 5};
constexpr std::array<int, kVariationKinds> kFillSixteenthsBeforeEnd{6, 8, 7, 10};
constexpr int kGhostToggleVariation = 3;

Toggle toggleOf(int variation, int barTicks, bool fillBase) noexcept
{
    const auto& table = fillBase ? kFillSixteenthsBeforeEnd : kStraightSixteenthsBeforeEnd;
    const int tick = barTicks - table[static_cast<std::size_t>(variation - 1)] * GrooveLibrary2::kTicksPerSixteenth;
    Toggle toggle{std::max(kMinimumToggleTick, tick), kKick, kNormalVelocity, 0.0f};
    if (variation == kGhostToggleVariation)
    {
        toggle.note = kSnare;
        toggle.velocity = kGhostVelocity;
        toggle.threshold = kSixteenthLayer;
    }
    return toggle;
}
}

DrumGroove GrooveLibrary2::resolve(DrumGroove groove, ImprovStyle followed) noexcept
{
    if (groove != DrumGroove::FollowStyle)
        return groove;
    switch (followed)
    {
    case ImprovStyle::Pop:
        return DrumGroove::Pop;
    case ImprovStyle::Rock:
        return DrumGroove::Rock;
    case ImprovStyle::Funk:
        return DrumGroove::Funk;
    case ImprovStyle::Latin:
        return DrumGroove::Samba;
    case ImprovStyle::Blues:
        return DrumGroove::Shuffle;
    case ImprovStyle::Bebop:
        return DrumGroove::Swing;
    case ImprovStyle::Ballad:
    case ImprovStyle::Classical:
        return DrumGroove::Ballad;
    case ImprovStyle::Modal:
    case ImprovStyle::Cinematic:
        return DrumGroove::HalfTime;
    case ImprovStyle::LoFi:
        return DrumGroove::LoFi;
    case ImprovStyle::Ambient:
        break;
    }
    return DrumGroove::AmbientPulse;
}

int GrooveLibrary2::ticksPerBar(const Meter& meter) noexcept
{
    return GrooveLibrary::ticksPerBar(meter) * kLegacyScale;
}

void GrooveLibrary2::convert(const GrooveBar& legacy, float complexity, KitBar& output) noexcept
{
    for (const auto& hit : legacy)
    {
        if (complexity + kThresholdEpsilon < hit.threshold)
            continue;
        KitHit converted;
        converted.tick = hit.tick * kLegacyScale;
        converted.note = hit.note;
        converted.velocity = hit.velocity;
        converted.limb = DrumKit::limbOf(hit.note);
        converted.lengthTicks = DrumKit::kDefaultLengthTicks;
        output.push_back(converted);
    }
}

void GrooveLibrary2::bar(DrumGroove groove, const Meter& meter, GrooveTemplate type, int barInPhrase,
                         GrooveBar2& output) noexcept
{
    output.clear();
    GrooveBar2 base;
    buildA(groove, meter, barInPhrase, base);
    const int barTicks = ticksPerBar(meter);
    switch (type)
    {
    case GrooveTemplate::A:
        output = base;
        break;
    case GrooveTemplate::B:
        lift(base, barTicks, output);
        break;
    case GrooveTemplate::C:
        sparse(base, barTicks, output);
        break;
    case GrooveTemplate::D:
        preFill(base, barTicks, output);
        break;
    case GrooveTemplate::V1:
        varied(base, 1, barTicks, false, output);
        break;
    case GrooveTemplate::V2:
        varied(base, 2, barTicks, false, output);
        break;
    case GrooveTemplate::V3:
        varied(base, 3, barTicks, false, output);
        break;
    case GrooveTemplate::V4:
        varied(base, 4, barTicks, false, output);
        break;
    }
}

void GrooveLibrary2::varied(const GrooveBar2& base, int variation, int barTicks, bool preFillBase,
                            GrooveBar2& output) noexcept
{
    output.clear();
    if (variation < 1 || variation > kMaximumVariation)
    {
        output = base;
        return;
    }
    const Toggle toggle = toggleOf(variation, barTicks, preFillBase);
    bool removed = false;
    for (const auto& hit : base)
    {
        const bool target = hit.tick == toggle.tick && hit.note == toggle.note && hit.threshold <= kGhostLayer;
        removed = removed || target;
        if (!target)
            output.push_back(hit);
    }
    if (!removed)
        put(output, toggle.tick, toggle.note, toggle.velocity, toggle.threshold);
}

void GrooveLibrary2::enabled(const GrooveBar2& source, float complexity, GrooveBar2& output) noexcept
{
    output.clear();
    for (const auto& hit : source)
        if (complexity + kThresholdEpsilon >= hit.threshold)
            output.push_back(hit);

    GrooveBar2 kept;
    for (const auto& hit : output)
    {
        const bool replaced = std::any_of(output.begin(), output.end(), [&](const GrooveHit2& other) {
            return other.tick == hit.tick && other.limb == hit.limb && other.threshold > hit.threshold;
        });
        if (!replaced)
            kept.push_back(hit);
    }
    output = kept;
}

void GrooveLibrary2::toKit(const GrooveBar2& source, KitBar& output) noexcept
{
    for (const auto& hit : source)
    {
        KitHit converted;
        converted.tick = hit.tick;
        converted.note = hit.note;
        converted.velocity = hit.velocity;
        converted.limb = hit.limb;
        converted.flam = (hit.flags & GrooveFlag::kFlam) != 0;
        converted.lengthTicks = DrumKit::kDefaultLengthTicks;
        converted.core = hit.threshold <= kCoreThresholdLimit;
        output.push_back(converted);
    }
}

GrooveSelection GrooveLibrary2::select(const SelectionRequest& request) noexcept
{
    const GrooveLetter letter = SectionProfile::grooveAt(request.section, request.barInSection, request.barsInSection);
    const auto bar = static_cast<std::uint64_t>(std::max<std::int64_t>(0, request.bar));
    Random random{Random::mix(request.seed, bar, kSelectStream)};
    const float draw = random.nextFloat();
    const int pick = 1 + random.nextInt(kVariationKinds);
    const int phrase = static_cast<int>(bar % static_cast<std::uint64_t>(kPhraseBars));

    if (letter == GrooveLetter::D)
        return {GrooveTemplate::D, request.barInSection + 1 == request.barsInSection ? 0 : pick};

    GrooveTemplate base = GrooveTemplate::A;
    if (letter == GrooveLetter::B)
        base = GrooveTemplate::B;
    else if (letter == GrooveLetter::C)
        base = GrooveTemplate::C;

    switch (phrase)
    {
    case 1:
        if (request.complexity + kThresholdEpsilon >= kRepeatFreeComplexity || draw < request.variation)
            return {base, pick};
        return {base, 0};
    case 3:
        if (base == GrooveTemplate::A && draw < kVariationFloor)
            return {GrooveTemplate::D, 0};
        return {base, kMaximumVariation};
    default:
        break;
    }
    return {base, 0};
}

void GrooveLibrary2::selected(DrumGroove groove, const Meter& meter, const GrooveSelection& selection, int barInPhrase,
                              GrooveBar2& output) noexcept
{
    GrooveBar2 base;
    bar(groove, meter, selection.base, barInPhrase, base);
    varied(base, selection.variation, ticksPerBar(meter), selection.base == GrooveTemplate::D, output);
}
}
