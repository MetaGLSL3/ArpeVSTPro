#include "Core/Improv/PhrasePlanner.h"
#include "Core/Improv/NoteSafetyGuard.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Core/Improv/ExpressionShaper.h"
#include "Core/Improv/HarmonicContext.h"
#include "Core/Improv/IntensityArc.h"
#include "Core/Improv/LineGenerator.h"
#include "Core/Improv/MelodicDevices.h"
#include "Core/Improv/MotifEngine.h"
#include "Core/Random.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/SongPlan.h"
#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/Meter.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr double kEpsilon = 1.0e-6;
constexpr double kPi = 3.14159265358979323846;
constexpr int kHighestNote = 127;
constexpr int kOctave = 12;
constexpr int kMajorSecond = 2;
constexpr int kMaximumSpans = 64;
constexpr int kMaximumTimes = 64;
constexpr int kMaximumCopies = 32;
constexpr int kMotifIdentityCount = 255;
constexpr int kPairBeats = 2;
constexpr std::uint64_t kMotifStream = 0x4d4f54;
constexpr std::uint64_t kPairStream = 0x504149;
constexpr std::uint64_t kLineStream = 0x4c494e;
constexpr std::uint64_t kOperationStream = 0x4f5052;
constexpr std::uint64_t kMemoryStream = 0x4d454d;
constexpr double kJitterFloor = 0.6;
constexpr double kJitterRange = 0.8;
constexpr double kApproachSpan = 2.5;
constexpr double kCreativityFloor = 0.4;
constexpr double kCreativityRange = 1.2;
constexpr std::uint16_t kMajorPentatonic = intervalMask({0, 2, 4, 7, 9});
constexpr std::uint16_t kMinorPentatonic = intervalMask({0, 3, 5, 7, 10});
constexpr std::uint16_t kBluesScale = intervalMask({0, 3, 5, 6, 7, 10});
constexpr std::uint16_t kLydianScale = intervalMask({0, 2, 4, 6, 7, 9, 11});
constexpr std::uint16_t kNoRestriction = 0xFFF;
constexpr std::array<float, 3> kAnswerFinalWeights{0.6f, 0.25f, 0.15f};
constexpr std::array<double, kMotifOperationCount> kOperationWeights{2.0, 3.0, 0.4, 1.5, 1.0, 0.15, 0.15, 0.1, 0.1, 0.3, 0.25, 1.0};

constexpr std::uint64_t kLengthStream = 0x4c454e;
constexpr std::uint64_t kPhraseStream = 0x504852;
constexpr std::uint64_t kCycleStream = 0x435943;
constexpr std::uint64_t kVelocityStream = 0x56454c;

constexpr double kContourBase = 0.75;
constexpr double kContourRange = 0.5;
constexpr double kBandCentreBase = 0.35;
constexpr double kBandCentreRange = 0.3;
constexpr double kPlateauHeight = 0.65;
constexpr double kWaveCycles = 1.5;
constexpr std::array<double, kContourCount> kPeakPositions{0.5, 0.1, 0.9, 0.1, 0.17, 0.5};
constexpr std::array<PhraseGoal, PhrasePlanner::kPhrasesPerArc> kPhraseGoals{
    PhraseGoal::Establish, PhraseGoal::Develop, PhraseGoal::Intensify,
    PhraseGoal::Answer, PhraseGoal::Resolve, PhraseGoal::LeaveSpace};
constexpr std::array<float, PhrasePlanner::kPhrasesPerArc> kArcIntensity{
    0.45f, 0.58f, 0.9f, 0.62f, 0.48f, 0.3f};
constexpr std::array<float, PhrasePlanner::kPhrasesPerArc> kArcDensity{
    0.85f, 1.0f, 1.15f, 0.9f, 0.75f, 0.5f};
constexpr std::array<float, PhrasePlanner::kPhrasesPerArc> kArcTension{
    0.55f, 0.72f, 0.9f, 0.58f, 0.3f, 0.2f};
constexpr std::array<float, kSectionTypeCount> kSectionDensityScales{
    0.8f, 0.9f, 1.0f, 1.08f, 0.95f, 1.12f, 0.72f, 0.78f};
constexpr std::array<std::array<float, kContourCount>, PhrasePlanner::kPhrasesPerArc> kGoalContourMultipliers{{
    {1.0f, 0.8f, 0.8f, 0.8f, 0.8f, 1.3f},
    {0.9f, 0.8f, 1.35f, 0.7f, 1.0f, 0.8f},
    {1.35f, 0.6f, 1.4f, 0.6f, 0.8f, 0.6f},
    {0.8f, 0.9f, 0.65f, 1.25f, 1.2f, 0.8f},
    {0.8f, 0.8f, 0.7f, 1.35f, 0.8f, 1.2f},
    {0.8f, 0.8f, 0.7f, 0.9f, 0.8f, 1.5f}
}};

constexpr int kFinalReduction = 4;
constexpr int kPickupReduction = 8;
constexpr int kLowestVelocity = 1;
constexpr int kHighestVelocity = 127;
constexpr float kMinimumLength = 1.0f / 24.0f;
constexpr double kBeatsPerTick = 1.0 / kTicksPerBeat;
constexpr int kLeapRepairPasses = 8;
constexpr int kComfortableReach = 5;
constexpr int kLeapRecoveryThreshold = 5;
constexpr int kLeapRecoveryStep = 2;
constexpr int kFallbackTierWeight = 100;
constexpr std::size_t kContextCacheSize = 128;

std::int64_t floorDivide(std::int64_t value, std::int64_t divisor) noexcept
{
    std::int64_t quotient = value / divisor;
    if (value % divisor != 0 && (value < 0) != (divisor < 0))
        --quotient;
    return quotient;
}

std::uint16_t keyMaskOf(const HarmonicContext& context) noexcept
{
    switch (context.songMode)
    {
    case SongMode::Dorian:
        return transposeMask(scaleIntervalMask(ScaleType::Dorian), context.key.root);
    case SongMode::Mixolydian:
        return transposeMask(scaleIntervalMask(ScaleType::Mixolydian), context.key.root);
    case SongMode::Major:
    case SongMode::Minor:
        return keyScaleMask(context.key);
    }
    return keyScaleMask(context.key);
}

int lengthFor(const ImprovSettings& settings, std::int64_t frame, std::int64_t position, std::int64_t startBar) noexcept
{
    Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(frame),
                              static_cast<std::uint64_t>(position) * 2 + kLengthStream)};
    const double draw = static_cast<double>(random.nextFloat());
    const double factor = IntensityArc::lengthFactor(IntensityArc::at(settings, startBar));
    int bars = static_cast<int>(std::ceil(static_cast<double>(settings.phraseBars) * factor - kEpsilon));
    if (draw < PhrasePlanner::kShorterWeight)
        bars -= 1;
    else if (draw >= 1.0 - PhrasePlanner::kLongerWeight)
        bars += 1;
    return std::clamp(bars, PhrasePlanner::kMinimumBars, PhrasePlanner::kMaximumBars);
}

Contour drawContour(Random& random, const std::array<float, kContourCount>& weights) noexcept
{
    double total = 0.0;
    for (const float weight : weights)
        total += static_cast<double>(std::max(weight, 0.0f));
    const double draw = static_cast<double>(random.nextFloat()) * total;
    double accumulated = 0.0;
    int chosen = 0;
    for (int index = 0; index < kContourCount; ++index)
    {
        const double weight = static_cast<double>(std::max(weights[static_cast<std::size_t>(index)], 0.0f));
        if (weight <= 0.0)
            continue;
        chosen = index;
        accumulated += weight;
        if (draw < accumulated)
            break;
    }
    return static_cast<Contour>(chosen);
}

int drawPickup(Random& random, float probability) noexcept
{
    if (static_cast<double>(random.nextFloat()) < static_cast<double>(probability))
        return 1 + random.nextInt(PhrasePlanner::kMaximumPickupEighths);
    return 0;
}

std::uint64_t contentSeed(const PhraseRequest& request, const PhraseSlot& slot) noexcept
{
    const ImprovSettings& settings = request.settings;
    if (settings.seedLock || request.source == nullptr)
        return settings.seed;
    const ChordSpan span = HarmonicContextBuilder::spanAt(
        *request.source, request.songPlan, settings.meter.barStart(slot.startBar));
    return Random::mix(settings.seed, static_cast<std::uint64_t>(span.cycle), kCycleStream);
}

int pickupOf(const PhraseRequest& request, const PhraseSlot& slot) noexcept
{
    Random random{Random::mix(contentSeed(request, slot), static_cast<std::uint64_t>(slot.index), kPhraseStream)};
    drawContour(random, request.style.contourWeights);
    return drawPickup(random, request.style.pickupProbability);
}

enum class Kind : std::uint8_t
{
    Free,
    Target,
    Climax,
    Device,
    Final,
    Motif
};

struct Onset
{
    double ppq = 0.0;
    double duration = 0.0;
    bool tie = false;
    Kind kind = Kind::Free;
    int pitch = -1;
    bool accent = false;
    bool line = false;
    bool rest = false;
    int copy = -1;
    int noteIndex = 0;
};

class Builder
{
public:
    Builder(const PhraseRequest& newRequest, const PhraseSlot& newSlot, PhrasePlan& newOutput) noexcept
        : request(newRequest), settings(newRequest.settings), progression(newRequest.source->progression),
          slot(newSlot), output(newOutput),
          meter(newRequest.settings.meter), rng(0), velocityRng(0), style(newRequest.style),
          seed(contentSeed(newRequest, newSlot))
    {
    }

    void build() noexcept;
    SafetyContext& guardContext() noexcept;

private:
    void setup() noexcept;
    void addPickup() noexcept;
    void addRhythm() noexcept;
    void addStructuralOnsets() noexcept;
    void finishPhrase() noexcept;
    void assignPitches() noexcept;
    void assignClimax() noexcept;
    void assignTargets() noexcept;
    void assignFinal() noexcept;
    void assignMotifPitches() noexcept;
    void assignDevices() noexcept;
    void assignLines() noexcept;
    int fallbackPitch(double ppq, int previous, int aim, int endPitch, int remaining, bool stableOnly,
                      int previousInterval = 0) noexcept;
    void limitFixedLeaps() noexcept;
    void unitBounds(std::size_t index, std::size_t& begin, std::size_t& last) const noexcept;
    bool shiftUnit(std::size_t index, int direction, int reference) noexcept;
    bool refitClimax(std::size_t index) noexcept;
    bool reachableDevice(std::size_t first, const DevicePitches& pitches) const noexcept;
    int fixedNeighbour(std::size_t index, int direction, int& freeBetween) const noexcept;
    void addMotifRhythm() noexcept;
    void normaliseOnsets() noexcept;
    Motif baseMotif() noexcept;
    MotifOperation drawOperation(Random& random, double total) const noexcept;
    Motif slotMotif(const Motif& first, std::int64_t index) const noexcept;
    Motif sourceMotif(const Motif& first) const noexcept;
    bool resolvesChromatics(std::size_t first, const DevicePitches& pitches) noexcept;
    bool applyPreTargetDevice(std::size_t target, std::size_t free) noexcept;
    bool applySpanDevice(std::size_t first, std::size_t count) noexcept;
    const HarmonicContext& contextAt(double ppq) noexcept;
    const ChordScale& scaleAt(double ppq) noexcept;
    std::uint16_t preferredMaskAt(double ppq) noexcept;
    std::uint16_t hardMaskAt(double ppq) noexcept;
    std::uint16_t safeMaskAt(double ppq) noexcept;
    bool devicesSafe(std::size_t first, const DevicePitches& pitches) noexcept;
    std::uint16_t ninthMaskAt(double ppq) noexcept;
    bool isStrong(double ppq) noexcept;
    void writeNotes() noexcept;

    Onset* insertOnset(double ppq) noexcept;
    void removeAfter(double limit) noexcept;
    int onsetIndexAt(double ppq) const noexcept;
    const PitchClassClasses& classesAt(double ppq) noexcept;
    Chord chordAt(double ppq) noexcept;
    double heightAt(double ppq) const noexcept;
    double desiredPitch(double ppq) const noexcept;
    int nearestPitch(int pitchClass, double desired) const noexcept;
    bool inRange(int pitch) const noexcept { return pitch >= low && pitch <= cap; }

    const PhraseRequest& request;
    const ImprovSettings& settings;
    const Progression& progression;
    PhraseSlot slot;
    PhrasePlan& output;
    Meter meter;
    Random rng;
    Random velocityRng;

    FixedVector<Onset, kMaxPhraseNotes> onsets;
    const StyleProfile& style;
    std::uint64_t seed;
    double releaseEnd = 0.0;
    LineGenerator line;
    Motif base{};
    FixedVector<Motif, kMaximumCopies> copyMotifs;
    FixedVector<double, kMaximumCopies> copyStarts;
    std::array<std::array<int, kMaxMotifNotes>, kMaximumCopies> copyPitchTargets{};
    struct ContextCacheEntry
    {
        int chordIndex = -1;
        std::int64_t cycle = 0;
        int barIndex = -1;
        HarmonicContext context{};
        bool ready = false;
    };
    std::array<ContextCacheEntry, kContextCacheSize> contextCache{};
    HarmonicContext invalidContext{};
    double densityJitter = 1.0;
    bool motifPhrase = false;
    bool answer = false;
    PhraseArcPlan arc{};

    double start = 0.0;
    double end = 0.0;
    double barBeats = 4.0;
    int low = 0;
    int high = 0;
    int cap = 0;
    int bandLow = 0;
    int bandHigh = 0;
    int centre = 0;
    int previousTarget = 0;
    Contour contour = Contour::Arch;
    int pickupEighths = 0;
    double soundingEnd = 0.0;
    bool anticipationAllowed = true;
    bool anticipated = false;
    int devicesApplied = 0;
    double intensity = 0.5;
    SafetyContext safety;
    bool safeActive = false;
    const HarmonicContext* latestContext = nullptr;
    double latestContextPpq = 0.0;
    std::uint16_t latestSafeMask = 0;
    double latestSafeMaskPpq = 0.0;
    bool hasLatestSafeMask = false;
};

SafetyContext& Builder::guardContext() noexcept
{
    safety.source = request.source;
    safety.songPlan = request.songPlan;
    safety.style = request.style.style;
    safety.safety = request.settings.safety;
    safety.low = request.settings.low;
    safety.high = request.settings.high;
    safety.meter = request.settings.meter;
    safety.others = nullptr;
    safety.otherCount = 0;
    return safety;
}

Chord Builder::chordAt(double ppq) noexcept
{
    return contextAt(ppq).current;
}

const HarmonicContext& Builder::contextAt(double ppq) noexcept
{
    if (latestContext != nullptr && ppq == latestContextPpq)
        return *latestContext;
    const ChordSpan span = HarmonicContextBuilder::spanAt(*request.source, request.songPlan, ppq);
    if (span.index < 0)
        return invalidContext;
    const std::uint64_t cycle = static_cast<std::uint64_t>(span.cycle);
    const Meter& contextMeter = request.songPlan != nullptr ? request.songPlan->meter : meter;
    const double songLength =
        request.songPlan != nullptr ? contextMeter.barStart(request.songPlan->totalBars) : 0.0;
    double localPpq = request.songPlan != nullptr && request.songPlan->end == SongEnd::Loop
                          ? ppq - static_cast<double>(span.cycle) * songLength
                          : ppq;
    if (request.songPlan != nullptr && request.songPlan->end == SongEnd::HoldLastChord &&
        localPpq >= songLength)
        localPpq = songLength - kEpsilon;
    const int barIndex =
        request.songPlan != nullptr ? static_cast<int>(contextMeter.barIndex(localPpq)) : -1;
    const std::size_t cacheIndex =
        static_cast<std::size_t>((static_cast<std::uint64_t>(span.index) * 31u + cycle) % contextCache.size());
    ContextCacheEntry& entry = contextCache[cacheIndex];
    if (!entry.ready || entry.chordIndex != span.index || entry.cycle != span.cycle || entry.barIndex != barIndex)
    {
        HarmonicContext context;
        if (!HarmonicContextBuilder::build(*request.source, request.songPlan, style.style, style.blueNotes, meter,
                                           ppq, nullptr, 0, context))
            return invalidContext;
        entry.chordIndex = span.index;
        entry.cycle = span.cycle;
        entry.barIndex = barIndex;
        entry.context = context;
        entry.ready = true;
    }

    HarmonicContext& context = entry.context;
    context.metricalWeight = contextMeter.metricWeight(ppq);
    context.simultaneousPitchClassMask = 0;
    if (request.arcPlanning && request.songPlan != nullptr)
    {
        const auto bar = contextMeter.barIndex(localPpq);
        if (bar >= 0 && bar < request.songPlan->totalBars)
        {
            const BarContext barContext = SongConductor::contextFor(*request.songPlan, static_cast<int>(bar));
            context.hasSongSection = barContext.active;
            if (barContext.active)
            {
                context.section = barContext.sectionType;
                context.sectionIndex = barContext.sectionIndex;
                context.barInSection = barContext.barInSection;
                context.barsInSection = barContext.barsInSection;
                const double position = contextMeter.positionInBar(localPpq) / contextMeter.beatsPerBar();
                context.sectionIntensity = static_cast<float>(
                    static_cast<double>(barContext.intensityStart) +
                    (static_cast<double>(barContext.intensityEnd) - barContext.intensityStart) * position);
                context.sectionCadence = barContext.transitionOut == TransitionKind::Cadence;
            }
        }
    }
    latestContext = &entry.context;
    latestContextPpq = ppq;
    return entry.context;
}

const ChordScale& Builder::scaleAt(double ppq) noexcept
{
    return contextAt(ppq).scale;
}

const PitchClassClasses& Builder::classesAt(double ppq) noexcept
{
    return contextAt(ppq).classes;
}

std::uint16_t Builder::ninthMaskAt(double ppq) noexcept
{
    const HarmonicContext& context = contextAt(ppq);
    const int ninth = pitchClassOf(context.current.root + kMajorSecond);
    return (context.scale.mask >> ninth & 1u) != 0 ? static_cast<std::uint16_t>(1u << ninth) : std::uint16_t{0};
}

std::uint16_t Builder::preferredMaskAt(double ppq) noexcept
{
    const HarmonicContext& context = contextAt(ppq);
    const Chord& chord = context.current;
    const Key key = context.key;

    switch (style.scalePreference)
    {
    case ScalePreference::ChordScale:
        return 0;
    case ScalePreference::MinorPentatonic:
        return transposeMask(isMajorType(chord.quality) ? kMajorPentatonic : kMinorPentatonic, chord.root);
    case ScalePreference::MajorPentatonic:
        return transposeMask(kMajorPentatonic, key.minor ? pitchClassOf(key.root + 3) : key.root);
    case ScalePreference::BluesScale:
        return isDominantType(chord.quality) || isMinorType(chord.quality) ? transposeMask(kBluesScale, chord.root) : 0;
    case ScalePreference::KeyScale:
        return keyMaskOf(context);
    case ScalePreference::Lydian:
        break;
    }
    return transposeMask(kLydianScale, chord.root);
}

std::uint16_t Builder::safeMaskAt(double ppq) noexcept
{
    if (!safeActive)
        return kNoRestriction;
    if (hasLatestSafeMask && ppq == latestSafeMaskPpq)
        return latestSafeMask;
    const SlotMasks masks = safety.masksAt(ppq);
    latestSafeMask = settings.safety == ImprovSafety::ResolvedChromatic
                         ? static_cast<std::uint16_t>(masks.allowed | masks.chromatic)
                         : masks.allowed;
    latestSafeMaskPpq = ppq;
    hasLatestSafeMask = true;
    return latestSafeMask;
}

bool Builder::devicesSafe(std::size_t first, const DevicePitches& pitches) noexcept
{
    for (std::size_t index = 0; index < pitches.size(); ++index)
        if ((safeMaskAt(onsets[first + index].ppq) >> pitchClassOf(pitches[index]) & 1u) == 0)
            return false;
    return true;
}

std::uint16_t Builder::hardMaskAt(double ppq) noexcept
{
    const std::uint16_t safe = safeMaskAt(ppq);
    if (!style.restrictToKey)
        return safe;
    const HarmonicContext& context = contextAt(ppq);
    const std::uint16_t key = keyMaskOf(context);
    const auto combined = static_cast<std::uint16_t>(key & safe);
    return combined != 0 ? combined : safe;
}

bool Builder::isStrong(double ppq) noexcept
{
    const Meter& contextMeter = request.songPlan != nullptr ? request.songPlan->meter : meter;
    return contextMeter.metricWeight(ppq) >= Meter::kBeatWeight - kEpsilon;
}

double Builder::heightAt(double ppq) const noexcept
{
    const double progress = std::clamp((ppq - start) / (end - start), 0.0, 1.0);
    return PhrasePlanner::contourHeight(contour, progress);
}

double Builder::desiredPitch(double ppq) const noexcept
{
    return static_cast<double>(bandLow) + heightAt(ppq) * static_cast<double>(bandHigh - bandLow);
}

int Builder::nearestPitch(int pitchClass, double desired) const noexcept
{
    int best = -1;
    double bestDistance = 0.0;
    for (int pitch = low; pitch <= cap; ++pitch)
    {
        if (pitchClassOf(pitch) != pitchClass)
            continue;
        const double distance = std::abs(static_cast<double>(pitch) - desired);
        if (best < 0 || distance < bestDistance)
        {
            best = pitch;
            bestDistance = distance;
        }
    }
    return best;
}

Onset* Builder::insertOnset(double ppq) noexcept
{
    if (onsets.size() >= static_cast<std::size_t>(kMaxPhraseNotes))
        return nullptr;

    Onset added;
    added.ppq = ppq;
    added.duration = PhrasePlanner::kEighthBeats;
    onsets.push_back(added);

    std::size_t position = onsets.size() - 1;
    while (position > 0 && onsets[position].ppq < onsets[position - 1].ppq)
    {
        std::swap(onsets[position], onsets[position - 1]);
        --position;
    }
    return &onsets[position];
}

int Builder::onsetIndexAt(double ppq) const noexcept
{
    for (std::size_t index = 0; index < onsets.size(); ++index)
        if (std::abs(onsets[index].ppq - ppq) < kEpsilon)
            return static_cast<int>(index);
    return -1;
}

void Builder::removeAfter(double limit) noexcept
{
    FixedVector<Onset, kMaxPhraseNotes> kept;
    for (const Onset& onset : onsets)
        if (onset.ppq <= limit + kEpsilon)
            kept.push_back(onset);
    onsets = kept;
}

void Builder::setup() noexcept
{
    barBeats = meter.beatsPerBar();
    start = meter.barStart(slot.startBar);
    end = start + static_cast<double>(slot.lengthBars) * barBeats;
    if (request.songPlan != nullptr && request.songPlan->end == SongEnd::Stop)
        end = std::min(end, request.songPlan->meter.barStart(request.songPlan->totalBars));
    releaseEnd = end;
    if (slot.nextStartBar > slot.startBar + slot.lengthBars)
    {
        const double slotBeats = meter.barStart(slot.nextStartBar) - start;
        const double rest = std::clamp(static_cast<double>(settings.rest), 0.0, PhrasePlanner::kMaximumRest);
        const double gap = std::max(PhrasePlanner::kMinimumGapBeats, std::round(rest * slotBeats));
        const double nextPickup =
            static_cast<double>(pickupOf(request, PhrasePlanner::slotAfter(settings, slot))) * PhrasePlanner::kEighthBeats;
        releaseEnd = std::max(end, meter.barStart(slot.nextStartBar) - std::max(gap, nextPickup));
    }
    rng = Random{Random::mix(seed, static_cast<std::uint64_t>(slot.index), kPhraseStream)};
    velocityRng = Random{Random::mix(seed, static_cast<std::uint64_t>(slot.index), kVelocityStream)};

    arc = request.arcPlanning ? PhrasePlanner::arcFor(slot.index) : PhraseArcPlan{};
    bool hasSectionContext = false;
    if (request.arcPlanning && request.songPlan != nullptr)
    {
        const HarmonicContext& sectionContext = contextAt(start);
        if (sectionContext.hasSongSection)
        {
            hasSectionContext = true;
            arc.hasSongSection = true;
            arc.section = sectionContext.section;
            arc.sectionIndex = sectionContext.sectionIndex;
            arc.barInSection = sectionContext.barInSection;
            arc.barsInSection = sectionContext.barsInSection;
            arc.sectionIntensity = sectionContext.sectionIntensity;
            arc.sectionCadence = sectionContext.sectionCadence;
            const std::size_t sectionIndex = static_cast<std::size_t>(sectionContext.section);
            arc.intensity = static_cast<float>(std::clamp(
                static_cast<double>(arc.intensity) +
                    (static_cast<double>(arc.sectionIntensity) - 0.5) * 0.25,
                0.0, 1.0));
            arc.density *= kSectionDensityScales[sectionIndex];
            arc.tension = static_cast<float>(std::clamp(
                static_cast<double>(arc.tension) +
                    (static_cast<double>(arc.sectionIntensity) - 0.5) * 0.2,
                0.0, 1.0));
        }
    }
    output.arc = arc;
    std::array<float, kContourCount> contourWeights = style.contourWeights;
    if (request.arcPlanning)
    {
        const auto& goalContourMultipliers = kGoalContourMultipliers[static_cast<std::size_t>(arc.goal)];
        for (std::size_t index = 0; index < contourWeights.size(); ++index)
            contourWeights[index] *= goalContourMultipliers[index];
    }
    contour = drawContour(rng, contourWeights);
    pickupEighths = drawPickup(rng, request.style.pickupProbability);
    const double motifChance = std::clamp(static_cast<double>(settings.motif) + static_cast<double>(style.motifBias), 0.0, 1.0);
    motifPhrase = static_cast<double>(rng.nextFloat()) < motifChance;
    answer = request.arcPlanning ? arc.goal == PhraseGoal::Answer : (slot.index & 1) != 0;
    densityJitter = (kJitterFloor + kJitterRange * static_cast<double>(rng.nextFloat())) *
                    (request.arcPlanning ? static_cast<double>(arc.density) : 1.0);

    const bool hasGap = slot.nextStartBar > slot.startBar + slot.lengthBars;
    const int nextPickup = hasGap ? 0 : pickupOf(request, PhrasePlanner::slotAfter(settings, slot));
    soundingEnd = end - static_cast<double>(nextPickup) * PhrasePlanner::kEighthBeats;
    anticipationAllowed = hasGap || nextPickup == 0;

    low = std::clamp(settings.low, 0, kHighestNote);
    high = std::clamp(settings.high, low + kOctave, kHighestNote);
    double baseIntensity = settings.intensityOverride >= 0.0f
                               ? static_cast<double>(settings.intensityOverride)
                               : settings.build ? IntensityArc::at(settings, slot.startBar)
                                                : static_cast<double>(settings.intensity);
    if (hasSectionContext && settings.intensityOverride < 0.0f && !settings.build)
        baseIntensity = std::clamp(baseIntensity + static_cast<double>(arc.sectionIntensity) - 0.5, 0.0, 1.0);
    intensity = request.arcPlanning && !settings.build
                    ? std::clamp(baseIntensity + (static_cast<double>(arc.intensity) - 0.5) * 0.3, 0.0, 1.0)
                    : baseIntensity;
    const double middle = static_cast<double>(low) +
                          static_cast<double>(high - low) * (kBandCentreBase + kBandCentreRange * intensity);
    const int widthSpan = std::max(0, request.style.bandWidthMaximum - request.style.bandWidthMinimum);
    const int width = request.style.bandWidthMinimum + rng.nextInt(widthSpan + 1);
    centre = std::clamp(static_cast<int>(std::lround(middle + IntensityArc::registerLift(intensity))), low, high);
    bandLow = std::clamp(centre - width / 2, low, high);
    bandHigh = std::clamp(centre + (width + 1) / 2, low, high);
    if (style.hardBand)
    {
        low = bandLow;
        high = std::max(bandHigh, low + kOctave);
    }
    cap = std::max(std::min(bandHigh, high), low + kOctave - 1);
    previousTarget = centre;

    if (request.arcPlanning && arc.goal == PhraseGoal::LeaveSpace)
    {
        const double cutoff = end - PhrasePlanner::kMinimumFinalBeats;
        soundingEnd = std::min(soundingEnd, cutoff);
        releaseEnd = std::min(releaseEnd, cutoff);
    }
}

void Builder::addPickup() noexcept
{
    if (request.songPlan != nullptr && request.songPlan->end != SongEnd::Loop && start <= 0.0)
        return;
    for (int eighth = pickupEighths; eighth >= 1; --eighth)
    {
        Onset onset;
        onset.ppq = start - static_cast<double>(eighth) * PhrasePlanner::kEighthBeats;
        onset.duration = PhrasePlanner::kEighthBeats;
        onsets.push_back(onset);
    }
}

void Builder::addRhythm() noexcept
{
    RhythmSequencer sequencer;
    RhythmSequencer pairSequencer;
    sequencer.begin();
    pairSequencer.begin();
    const double intensityFactor = IntensityArc::densityFactor(intensity);
    const GridRate finest = IntensityArc::finestRate(settings.rate, intensity);
    const double length = end - start;
    const auto pair = static_cast<std::int64_t>(slot.index >> 1);

    for (std::int64_t beat = 0; start + static_cast<double>(beat) < end - kEpsilon;)
    {
        if (onsets.size() >= static_cast<std::size_t>(PhrasePlanner::kRhythmNoteLimit))
            break;

        const bool paired = beat < kPairBeats;
        const double beatStart = start + static_cast<double>(beat);
        const double height = paired ? (1.0 - kContourBase) / kContourRange
                                     : PhrasePlanner::contourHeight(contour, (beatStart - start) / length);
        const double target = RhythmVocabulary::targetDensity(static_cast<double>(settings.density), intensityFactor,
                                                              kContourBase + kContourRange * height) *
                              static_cast<double>(style.densityScale) * (paired ? 1.0 : densityJitter);
        RhythmRequest rhythm;
        rhythm.density = target;
        rhythm.syncopation = RhythmVocabulary::syncopationTarget(static_cast<double>(settings.syncopation) + static_cast<double>(style.syncopationBoost), target);
        rhythm.variety = settings.rhythmVariety;
        rhythm.rate = finest;
        rhythm.style = style.rhythm;
        rhythm.seed = paired ? Random::mix(seed, kPairStream, 0) : seed;
        rhythm.phraseIndex = paired ? pair : slot.index;
        rhythm.beatIndex = beat;

        const RhythmCell& cell =
            RhythmVocabulary::cell(paired ? pairSequencer.next(rhythm) : sequencer.next(rhythm));
        for (int index = 0; index < cell.onsetCount; ++index)
        {
            const RhythmOnset& source = cell.onsets[static_cast<std::size_t>(index)];
            const double ppq = beatStart + static_cast<double>(source.tick) * kBeatsPerTick;
            if (ppq >= end - kEpsilon || onsets.size() >= static_cast<std::size_t>(PhrasePlanner::kRhythmNoteLimit))
                break;

            Onset onset;
            onset.ppq = ppq;
            onset.duration = static_cast<double>(source.duration) * kBeatsPerTick;
            onset.tie = source.tieOver;
            onset.accent = source.accent || onset.duration >= 1.0 - kEpsilon ||
                           meter.metricWeight(ppq) <= Meter::kOtherWeight + kEpsilon;
            onsets.push_back(onset);
        }
        beat += cell.span;
    }
}

Motif Builder::baseMotif() noexcept
{
    const std::int64_t sourceIndex = request.arcPlanning
                                        ? floorDivide(slot.index, PhrasePlanner::kPhrasesPerArc)
                                        : slot.index / PhrasePlanner::kPhrasesPerFrame;
    Random random{Random::mix(seed, static_cast<std::uint64_t>(sourceIndex), kMotifStream)};
    const auto pair = sourceIndex;
    Motif motif;
    int step = 0;

    for (int beat = 0; beat < 4 && motif.count < kMaxMotifNotes; ++beat)
    {
        RhythmRequest rhythm;
        rhythm.density = std::max(1.5, RhythmVocabulary::targetDensity(static_cast<double>(settings.density), 1.0, 1.0) *
                                           static_cast<double>(style.densityScale));
        rhythm.syncopation = RhythmVocabulary::syncopationTarget(static_cast<double>(settings.syncopation) + static_cast<double>(style.syncopationBoost), rhythm.density);
        rhythm.rate = settings.rate;
        rhythm.style = style.rhythm;
        rhythm.seed = seed;
        rhythm.phraseIndex = pair;
        rhythm.beatIndex = beat;
        const RhythmCell& cell = RhythmVocabulary::cell(RhythmVocabulary::choose(rhythm));
        for (int index = 0; index < cell.onsetCount && motif.count < kMaxMotifNotes; ++index)
        {
            const RhythmOnset& source = cell.onsets[static_cast<std::size_t>(index)];
            MotifNote note;
            note.tick = static_cast<std::int16_t>(beat * kTicksPerBeat + source.tick);
            note.duration = source.duration;
            if (motif.count > 0)
            {
                int move = random.nextInt(5) - 2;
                move = move == 0 ? 1 : move;
                step += move;
            }
            note.step = static_cast<std::int8_t>(step);
            motif.push(note);
        }
        if (motif.count >= 3 && beat >= 1)
            break;
    }

    while (motif.count < 3)
    {
        MotifNote note;
        note.tick = static_cast<std::int16_t>(motif.count * kTicksPerBeat);
        note.duration = kTicksPerBeat;
        step += 1 + random.nextInt(2);
        note.step = static_cast<std::int8_t>(step);
        motif.push(note);
    }
    return motif;
}

MotifOperation Builder::drawOperation(Random& random, double total) const noexcept
{
    const double draw = static_cast<double>(random.nextFloat()) * total;
    double accumulated = 0.0;
    MotifOperation operation = MotifOperation::Repeat;
    for (int index = 0; index < kMotifOperationCount; ++index)
    {
        accumulated += kOperationWeights[static_cast<std::size_t>(index)];
        operation = static_cast<MotifOperation>(index);
        if (draw < accumulated)
            break;
    }
    if (operation == MotifOperation::ChromaticSequence && style.chromaticFactor <= 0.0f)
        operation = MotifOperation::DiatonicSequence;
    return operation;
}

Motif Builder::slotMotif(const Motif& first, std::int64_t index) const noexcept
{
    const std::int64_t interval = request.arcPlanning ? PhrasePlanner::kPhrasesPerArc : PhrasePlanner::kPhrasesPerFrame;
    const std::int64_t intervalStart = request.arcPlanning
                                          ? floorDivide(index, interval) * interval
                                          : (index / interval) * interval;
    if (index <= intervalStart)
        return first;
    double total = 0.0;
    for (const double weight : kOperationWeights)
        total += weight;
    Random random{Random::mix(seed, static_cast<std::uint64_t>(index), kMemoryStream)};
    const MotifOperation operation = drawOperation(random, total);
    const int amount = (random.nextInt(2) == 0 ? -1 : 1) * (1 + random.nextInt(2));
    return MotifEngine::develop(first, operation, amount);
}

Motif Builder::sourceMotif(const Motif& first) const noexcept
{
    if (request.arcPlanning)
    {
        const std::int64_t arcStart =
            floorDivide(slot.index, PhrasePlanner::kPhrasesPerArc) * PhrasePlanner::kPhrasesPerArc;
        MotifMemory memory;
        for (std::int64_t earlier = std::max(arcStart, slot.index - kMotifMemorySize);
             earlier < slot.index; ++earlier)
            memory.push(slotMotif(first, earlier));

        if (arc.goal == PhraseGoal::Answer && memory.size() > 0)
            return memory.recent(0);
        if (arc.goal == PhraseGoal::Establish)
            return first;
        if (arc.goal == PhraseGoal::Develop || arc.goal == PhraseGoal::Intensify)
            return slotMotif(first, slot.index);
        if (memory.size() == 0)
            return first;

        Random random{Random::mix(seed, static_cast<std::uint64_t>(slot.index), kMemoryStream + 1)};
        return memory.recent(random.nextInt(memory.size()));
    }

    const std::int64_t question = slot.index - (slot.index & 1);
    const std::int64_t intervalStart = (question / PhrasePlanner::kPhrasesPerFrame) *
                                       PhrasePlanner::kPhrasesPerFrame;
    MotifMemory memory;
    for (std::int64_t earlier = std::max(intervalStart, question - kMotifMemorySize); earlier < question; ++earlier)
        memory.push(slotMotif(first, earlier));
    if (memory.size() == 0)
        return first;
    Random random{Random::mix(seed, static_cast<std::uint64_t>(question), kMemoryStream + 1)};
    return memory.recent(random.nextInt(memory.size()));
}

void Builder::addMotifRhythm() noexcept
{
    base = sourceMotif(baseMotif());
    double total = 0.0;
    for (const double weight : kOperationWeights)
        total += weight;

    Random operations{Random::mix(seed, static_cast<std::uint64_t>(slot.index >> 1), kOperationStream)};
    double cursor = start;
    for (int copy = 0; copy < kMaximumCopies && cursor < soundingEnd - kEpsilon; ++copy)
    {
        MotifOperation operation = MotifOperation::Repeat;
        int amount = 1;
        if (copy > 0)
        {
            operation = drawOperation(operations, total);
            amount = (operations.nextInt(2) == 0 ? -1 : 1) * (1 + operations.nextInt(2));
        }

        const Motif developed = MotifEngine::develop(base, operation, amount);
        copyMotifs.push_back(developed);
        copyStarts.push_back(cursor);
        for (int index = 0; index < developed.count; ++index)
        {
            const MotifNote& source = developed.notes[static_cast<std::size_t>(index)];
            const double ppq = cursor + static_cast<double>(source.tick) * kBeatsPerTick;
            if (ppq >= end - kEpsilon || onsets.size() >= static_cast<std::size_t>(PhrasePlanner::kRhythmNoteLimit))
                break;

            Onset onset;
            onset.ppq = ppq;
            onset.duration = static_cast<double>(source.duration) * kBeatsPerTick;
            onset.kind = source.free ? Kind::Free : Kind::Motif;
            onset.copy = copy;
            onset.noteIndex = index;
            onset.accent = index == 0;
            onsets.push_back(onset);
        }
        const double beats = std::max(1.0, std::ceil(static_cast<double>(developed.lengthTicks()) * kBeatsPerTick - kEpsilon));
        cursor += beats;
    }
}

void Builder::normaliseOnsets() noexcept
{
    for (std::size_t index = 1; index < onsets.size(); ++index)
        for (std::size_t position = index; position > 0 && onsets[position].ppq < onsets[position - 1].ppq; --position)
            std::swap(onsets[position], onsets[position - 1]);

    FixedVector<Onset, kMaxPhraseNotes> unique;
    for (const Onset& onset : onsets)
        if (unique.size() == 0 || onset.ppq > unique[unique.size() - 1].ppq + kEpsilon)
            unique.push_back(onset);
    onsets = unique;
}

void Builder::assignMotifPitches() noexcept
{
    double previousAnchor = -1.0;
    for (std::size_t copy = 0; copy < copyMotifs.size(); ++copy)
    {
        const double copyStart = copyStarts[copy];
        const std::uint16_t chordMask = pitchClassMask(chordAt(copyStart));
        const double desired = previousAnchor < 0.0 ? desiredPitch(copyStart) : previousAnchor;
        int anchor = MotifEngine::nearestInMask(static_cast<int>(std::lround(desired)), chordMask, low, cap);
        if (anchor < 0)
            anchor = centre;

        std::array<int, kMaxMotifNotes> pitches{};
        MotifEngine::realize(copyMotifs[copy], anchor, scaleAt(copyStart).mask, low, cap, pitches.data());
        copyPitchTargets[copy] = pitches;
        previousAnchor = static_cast<double>(anchor);

        for (Onset& onset : onsets)
        {
            if (onset.kind != Kind::Motif || onset.copy != static_cast<int>(copy))
                continue;

            int pitch = pitches[static_cast<std::size_t>(onset.noteIndex)];
            const NoteClass noteClass = ChordScaleSelector::classOf(classesAt(onset.ppq), pitch);
            if (isStrong(onset.ppq) && noteClass != NoteClass::ChordTone && noteClass != NoteClass::GuideTone)
            {
                const int snapped = MotifEngine::nearestInMask(pitch, pitchClassMask(chordAt(onset.ppq)), low, cap);
                pitch = snapped >= 0 ? snapped : pitch;
            }
            if (ChordScaleSelector::classOf(classesAt(onset.ppq), pitch) == NoteClass::Chromatic)
            {
                const int fitted = MotifEngine::nearestInMask(pitch, scaleAt(onset.ppq).mask, low, cap);
                pitch = fitted >= 0 ? fitted : pitch;
            }
            const std::uint16_t safe = safeMaskAt(onset.ppq);
            if ((safe >> pitchClassOf(pitch) & 1u) == 0)
            {
                const int fitted = MotifEngine::nearestInMask(pitch, safe, low, cap);
                pitch = fitted >= 0 ? fitted : pitch;
            }
            onset.pitch = pitch;
            copyPitchTargets[copy][static_cast<std::size_t>(onset.noteIndex)] = pitch;
        }
    }
}

void Builder::addStructuralOnsets() noexcept
{
    FixedVector<double, kMaximumTimes> times;
    const auto addTime = [&](double ppq) {
        if (ppq < start - kEpsilon || ppq >= end - kEpsilon)
            return;
        for (const double known : times)
            if (std::abs(known - ppq) < kEpsilon)
                return;
        times.push_back(ppq);
    };

    if (request.songPlan != nullptr)
    {
        const Meter& songMeter = request.songPlan->meter;
        const std::int64_t firstBar = songMeter.barIndex(start);
        const std::int64_t lastBar = songMeter.barIndex(end - kEpsilon);
        for (std::int64_t bar = firstBar; bar <= lastBar; ++bar)
        {
            const BarContext section = SongConductor::contextFor(*request.songPlan, static_cast<int>(bar));
            const bool sectionCadence = section.active && section.transitionOut == TransitionKind::Cadence &&
                                        section.barInSection + 1 == section.barsInSection;
            if (sectionCadence)
                addTime(songMeter.barStart(bar + 1));
        }
    }

    ChordSpan span = HarmonicContextBuilder::spanAt(*request.source, request.songPlan, start);
    if (span.index < 0)
        return;
    for (int guard = 0; guard < kMaximumSpans && span.start < end - kEpsilon; ++guard)
    {
        if (span.start >= start - kEpsilon)
            addTime(span.start);

        if (span.end - span.start >= barBeats - kEpsilon)
        {
            const double from = std::max(span.start, start);
            std::int64_t bar = meter.barIndex(from);
            if (meter.barStart(bar) < from - kEpsilon)
                ++bar;
            for (; meter.barStart(bar) < std::min(span.end, end) - kEpsilon; ++bar)
                addTime(meter.barStart(bar));
        }
        span = HarmonicContextBuilder::spanAt(*request.source, request.songPlan, span.end + kEpsilon);
        if (span.index < 0)
            break;
    }

    for (const double time : times)
    {
        const int existing = onsetIndexAt(time);
        Onset* onset = existing >= 0 ? &onsets[static_cast<std::size_t>(existing)] : insertOnset(time);
        if (onset != nullptr)
            onset->kind = Kind::Target;
    }
}

void Builder::finishPhrase() noexcept
{
    const ChordSpan endingSpan = HarmonicContextBuilder::spanAt(*request.source, request.songPlan, end - kEpsilon);
    const double chordAtEnd = endingSpan.index >= 0 ? endingSpan.end : end;
    const bool changesAtEnd = std::abs(chordAtEnd - end) < kEpsilon;
    const HarmonicContext endingContext = contextAt(end - kEpsilon);
    anticipated = (!request.arcPlanning || arc.goal != PhraseGoal::LeaveSpace) && changesAtEnd &&
                  endingContext.hasNextChord && anticipationAllowed &&
                  static_cast<double>(rng.nextFloat()) < static_cast<double>(request.style.anticipationProbability);

    removeAfter(soundingEnd - PhrasePlanner::kMinimumFinalBeats);
    if (anticipated)
    {
        const double ppq = end - PhrasePlanner::kEighthBeats;
        if (Onset* onset = insertOnset(ppq))
        {
            onset->kind = Kind::Final;
            onset->tie = true;
        }
        return;
    }

    int last = -1;
    for (std::size_t index = 0; index < onsets.size(); ++index)
        if (onsets[index].ppq >= start - kEpsilon)
            last = static_cast<int>(index);

    if (last < 0)
    {
        if (Onset* onset = insertOnset(start))
            onset->kind = Kind::Final;
        return;
    }
    onsets[static_cast<std::size_t>(last)].kind = Kind::Final;
}

void Builder::assignClimax() noexcept
{
    const double ideal = start + kPeakPositions[static_cast<std::size_t>(contour)] * (end - start);
    int best = -1;
    double bestDistance = 0.0;
    for (std::size_t index = 0; index < onsets.size(); ++index)
    {
        const Onset& onset = onsets[index];
        if ((onset.kind != Kind::Free && onset.kind != Kind::Motif) || onset.ppq < start - kEpsilon)
            continue;
        const double distance = std::abs(onset.ppq - ideal);
        if (best < 0 || distance < bestDistance)
        {
            best = static_cast<int>(index);
            bestDistance = distance;
        }
    }
    if (best < 0)
        return;

    Onset& onset = onsets[static_cast<std::size_t>(best)];
    const PitchClassClasses& classes = classesAt(onset.ppq);
    const auto acceptable = [&](int pitch) {
        const NoteClass noteClass = ChordScaleSelector::classOf(classes, pitch);
        return noteClass == NoteClass::ChordTone || noteClass == NoteClass::GuideTone ||
               noteClass == NoteClass::Tension;
    };

    const int ceiling = std::min(bandHigh, high);
    const int lowest = low + kOctave - 1;
    int pitch = -1;
    for (int candidate = std::max(ceiling, lowest); candidate >= lowest && pitch < 0; --candidate)
        pitch = acceptable(candidate) ? candidate : -1;
    for (int candidate = ceiling + 1; candidate <= high && pitch < 0; ++candidate)
        pitch = acceptable(candidate) ? candidate : -1;
    if (pitch < 0)
        return;

    onset.kind = Kind::Climax;
    onset.pitch = pitch;
    cap = pitch;
}

void Builder::assignTargets() noexcept
{
    for (Onset& onset : onsets)
    {
        if (onset.kind != Kind::Target)
            continue;

        const Chord chord = chordAt(onset.ppq);
        std::uint16_t mask = ChordScaleSelector::guideToneMask(chord);
        if (mask == 0)
            mask = pitchClassMask(chord);

        const double desired = desiredPitch(onset.ppq);
        int best = -1;
        int bestMotion = 0;
        for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
        {
            if ((mask >> pitchClass & 1u) == 0)
                continue;
            const int pitch = nearestPitch(pitchClass, desired);
            if (pitch < 0)
                continue;
            const int motion = std::abs(pitch - previousTarget);
            if (best < 0 || motion < bestMotion)
            {
                best = pitch;
                bestMotion = motion;
            }
        }
        onset.pitch = best;
        if (best >= 0)
            previousTarget = best;
    }
}

void Builder::assignFinal() noexcept
{
    bool endsOnChordChange = false;
    bool endsOnSectionCadence = false;
    if (request.arcPlanning)
    {
        const ChordSpan endingSpan =
            HarmonicContextBuilder::spanAt(*request.source, request.songPlan, end - kEpsilon);
        endsOnChordChange = endingSpan.index >= 0 && std::abs(endingSpan.end - end) < kEpsilon;
        if (request.songPlan != nullptr)
        {
            const Meter& songMeter = request.songPlan->meter;
            const std::int64_t endingBar = songMeter.barIndex(end - kEpsilon);
            const BarContext section = SongConductor::contextFor(*request.songPlan, static_cast<int>(endingBar));
            endsOnSectionCadence = section.active && section.transitionOut == TransitionKind::Cadence &&
                                   section.barInSection + 1 == section.barsInSection &&
                                   std::abs(songMeter.barStart(endingBar + 1) - end) < kEpsilon;
        }
    }

    for (Onset& onset : onsets)
    {
        if (onset.kind != Kind::Final)
            continue;

        Chord chord = anticipated ? chordAt(end + kEpsilon) : chordAt(onset.ppq);
        if (request.arcPlanning)
        {
            const HarmonicContext& endingContext = contextAt(end - kEpsilon);
            chord = endingContext.current;
            if (endingContext.cadenceApproach && endingContext.hasResolution &&
                (arc.goal == PhraseGoal::Resolve || endsOnChordChange || endsOnSectionCadence))
                chord = endingContext.resolution;
            else if (arc.goal == PhraseGoal::Resolve)
                chord = endsOnChordChange && endingContext.hasNextChord ? endingContext.next : endingContext.current;
            else if (endsOnChordChange && endingContext.hasNextChord)
                chord = endingContext.next;
            else if (endsOnSectionCadence && endingContext.hasNextChord)
                chord = endingContext.next;
        }
        const std::uint8_t third = requiredTones(chord)[0];
        const int fifth = (chord.quality == ChordQuality::Diminished || chord.quality == ChordQuality::HalfDiminished ||
                           chord.quality == ChordQuality::Diminished7)
                              ? pitchClassOf(chord.root + 6)
                              : pitchClassOf(chord.root + 7);
        const std::array<int, 3> candidates{chord.root, third, fifth};

        const auto& weights = answer ? kAnswerFinalWeights : request.style.finalToneWeights;
        double total = 0.0;
        for (const float weight : weights)
            total += static_cast<double>(std::max(weight, 0.0f));
        const double draw = static_cast<double>(rng.nextFloat()) * total;
        double accumulated = 0.0;
        std::size_t chosen = 0;
        for (std::size_t index = 0; index < candidates.size(); ++index)
        {
            const double weight = static_cast<double>(std::max(weights[index], 0.0f));
            if (weight <= 0.0)
                continue;
            chosen = index;
            accumulated += weight;
            if (draw < accumulated)
                break;
        }

        const int pitch = nearestPitch(candidates[chosen], desiredPitch(onset.ppq));
        onset.pitch = pitch >= 0 ? pitch : centre;
    }
}

void Builder::assignPitches() noexcept
{
    assignClimax();
    assignTargets();
    assignFinal();
    assignMotifPitches();
    assignDevices();
    limitFixedLeaps();
    assignLines();
}

bool Builder::resolvesChromatics(std::size_t first, const DevicePitches& pitches) noexcept
{
    for (std::size_t index = 0; index < pitches.size(); ++index)
    {
        const PitchClassClasses& classes = classesAt(onsets[first + index].ppq);
        if (ChordScaleSelector::classOf(classes, pitches[index]) != NoteClass::Chromatic)
            continue;
        if (index + 1 >= pitches.size() || std::abs(pitches[index + 1] - pitches[index]) != 1)
            return false;
    }
    return true;
}

bool Builder::applyPreTargetDevice(std::size_t target, std::size_t free) noexcept
{
    const Onset& anchor = onsets[target];
    const ChordScale& scale = scaleAt(anchor.ppq);
    const std::uint16_t mask = style.restrictToKey ? hardMaskAt(anchor.ppq) : scale.mask;
    const DeviceContext context{anchor.pitch, mask, low, cap};
    const bool chromatic = style.chromaticFactor > 0.0f && (!safeActive || settings.safety == ImprovSafety::ResolvedChromatic);
    const double creativity = kCreativityFloor + kCreativityRange * std::clamp(static_cast<double>(settings.creativity), 0.0, 1.0);

    struct Candidate
    {
        MelodicDevice device;
        DevicePitches pitches;
        double weight;
    };
    FixedVector<Candidate, 8> candidates;
    const auto probability = [&](MelodicDevice device) {
        return static_cast<double>(style.deviceProbability[static_cast<std::size_t>(device)]);
    };
    const auto offer = [&](MelodicDevice device, const DevicePitches& pitches) {
        const std::size_t extra = pitches.size() - 1;
        if (extra > free || !MelodicDevices::fits(pitches, low, cap) || !resolvesChromatics(target - extra, pitches) ||
            !reachableDevice(target - extra, pitches) || !devicesSafe(target - extra, pitches))
            return;
        if (style.restrictToKey)
            for (const int pitch : pitches)
                if ((hardMaskAt(anchor.ppq) >> pitchClassOf(pitch) & 1u) == 0)
                    return;
        candidates.push_back({device, pitches, probability(device)});
    };

    if (chromatic)
    {
        offer(MelodicDevice::Enclosure, MelodicDevices::enclosure(context));
        offer(MelodicDevice::ChromaticApproach, MelodicDevices::chromaticApproach(context));
        offer(MelodicDevice::DoubleChromatic, MelodicDevices::doubleChromatic(context));
    }
    else
    {
        if (settings.safety != ImprovSafety::Free)
            offer(MelodicDevice::Enclosure, MelodicDevices::diatonicEnclosure(context));
        offer(MelodicDevice::ChromaticApproach, MelodicDevices::diatonicApproach(context));
    }

    const bool forced = settings.approach;
    if (!forced)
    {
        DeviceContext runContext = context;
        const Chord chord = chordAt(anchor.ppq);
        std::uint16_t bebop = mask;
        const int rootInterval = chord.root;
        const bool hasFlatSeventh = (mask >> pitchClassOf(rootInterval + 10) & 1u) != 0;
        const bool hasSeventh = (mask >> pitchClassOf(rootInterval + 11) & 1u) != 0;
        if (hasFlatSeventh && !hasSeventh)
            bebop = static_cast<std::uint16_t>(bebop | (1u << pitchClassOf(rootInterval + 11)));
        else if (hasSeventh)
            bebop = static_cast<std::uint16_t>(bebop | (1u << pitchClassOf(rootInterval + 8)));
        runContext.scaleMask = bebop;
        offer(MelodicDevice::BebopRun, MelodicDevices::bebopRun(runContext, static_cast<int>(std::min<std::size_t>(free + 1, 6))));
        offer(MelodicDevice::NeighbourTurn, MelodicDevices::neighbourTurn(context));
    }

    if (candidates.size() == 0)
        return false;

    std::size_t chosen = candidates.size();
    if (forced)
    {
        double total = 0.0;
        for (const Candidate& candidate : candidates)
            total += candidate.weight + 1.0e-3;
        const double draw = static_cast<double>(rng.nextFloat()) * total;
        double accumulated = 0.0;
        for (std::size_t index = 0; index < candidates.size(); ++index)
        {
            accumulated += candidates[index].weight + 1.0e-3;
            chosen = index;
            if (draw < accumulated)
                break;
        }
    }
    else
    {
        for (std::size_t index = 0; index < candidates.size(); ++index)
            if (static_cast<double>(rng.nextFloat()) < candidates[index].weight * creativity)
            {
                chosen = index;
                break;
            }
    }
    if (chosen >= candidates.size())
        return false;

    const DevicePitches& pitches = candidates[chosen].pitches;
    const std::size_t first = target - (pitches.size() - 1);
    for (std::size_t index = 0; index + 1 < pitches.size(); ++index)
    {
        onsets[first + index].kind = Kind::Device;
        onsets[first + index].pitch = pitches[index];
        onsets[first + index].copy = devicesApplied;
    }
    ++devicesApplied;
    return true;
}

bool Builder::applySpanDevice(std::size_t first, std::size_t count) noexcept
{
    const double creativity = kCreativityFloor + kCreativityRange * std::clamp(static_cast<double>(settings.creativity), 0.0, 1.0);
    const double ppq = onsets[first].ppq;
    const Chord chord = chordAt(ppq);
    const auto desired = static_cast<int>(std::lround(desiredPitch(ppq)));

    DevicePitches pitches;
    const auto arpeggioChance = static_cast<double>(style.deviceProbability[static_cast<std::size_t>(MelodicDevice::Arpeggio)]);
    const auto lickChance = static_cast<double>(style.deviceProbability[static_cast<std::size_t>(MelodicDevice::BluesLick)]);

    if (count >= 4 && static_cast<double>(rng.nextFloat()) < arpeggioChance * creativity)
    {
        const std::uint8_t third = requiredTones(chord)[0];
        const bool diminished = chord.quality == ChordQuality::Diminished || chord.quality == ChordQuality::HalfDiminished ||
                                chord.quality == ChordQuality::Diminished7;
        const int fifth = pitchClassOf(chord.root + (diminished ? 6 : 7));
        const std::uint16_t chordMask = pitchClassMask(chord);
        int seventh = pitchClassOf(chord.root + 10);
        for (int interval : {11, 10, 9})
            if ((chordMask >> pitchClassOf(chord.root + interval) & 1u) != 0)
            {
                seventh = pitchClassOf(chord.root + interval);
                break;
            }
        const std::uint16_t scaleTones = scaleAt(ppq).mask;
        int ninth = -1;
        for (const int interval : {2, 1, 3})
            if (ninth < 0 && (scaleTones >> pitchClassOf(chord.root + interval) & 1u) != 0)
                ninth = pitchClassOf(chord.root + interval);
        const int startPitch = MotifEngine::nearestInMask(desired - kOctave / 2, static_cast<std::uint16_t>(1u << third), low, cap);
        if (startPitch >= 0 && ninth >= 0)
            pitches = MelodicDevices::arpeggio(third, fifth, seventh, ninth, startPitch);
    }
    else if (count >= 4 && static_cast<double>(rng.nextFloat()) < lickChance * creativity)
    {
        const int rootPitch = MotifEngine::nearestInMask(desired - kOctave / 2, static_cast<std::uint16_t>(1u << chord.root), low, cap);
        if (rootPitch >= 0)
            pitches = MelodicDevices::bluesLick(rootPitch);
    }

    if (pitches.size() == 0 || pitches.size() > count || !MelodicDevices::fits(pitches, low, cap) ||
        !resolvesChromatics(first, pitches) || !reachableDevice(first, pitches) || !devicesSafe(first, pitches))
        return false;
    if (style.restrictToKey)
        for (const int pitch : pitches)
            if ((hardMaskAt(ppq) >> pitchClassOf(pitch) & 1u) == 0)
                return false;

    for (std::size_t index = 0; index < pitches.size() && index < count; ++index)
    {
        onsets[first + index].kind = Kind::Device;
        onsets[first + index].pitch = pitches[index];
        onsets[first + index].copy = devicesApplied;
    }
    ++devicesApplied;
    return true;
}

void Builder::assignDevices() noexcept
{
    for (std::size_t index = 1; index < onsets.size(); ++index)
    {
        const Onset& target = onsets[index];
        if (target.kind != Kind::Target || target.pitch < 0 || target.ppq <= start + kEpsilon)
            continue;

        std::size_t free = 0;
        while (free < 6 && index > free && onsets[index - 1 - free].kind == Kind::Free &&
               target.ppq - onsets[index - 1 - free].ppq <= kApproachSpan)
            ++free;
        if (free > 0)
            applyPreTargetDevice(index, free);
    }

    for (std::size_t index = 0; index < onsets.size();)
    {
        std::size_t run = 0;
        while (index + run < onsets.size() && onsets[index + run].kind == Kind::Free)
            ++run;
        if (run >= 4 && applySpanDevice(index, run))
            index += 4;
        else
            index += run + 1;
    }
}

void Builder::unitBounds(std::size_t index, std::size_t& begin, std::size_t& last) const noexcept
{
    begin = index;
    last = index;
    const Kind kind = onsets[index].kind;
    if (kind == Kind::Motif)
    {
        const int copy = onsets[index].copy;
        while (begin > 0 && onsets[begin - 1].kind == Kind::Motif && onsets[begin - 1].copy == copy)
            --begin;
        while (last + 1 < onsets.size() && onsets[last + 1].kind == Kind::Motif && onsets[last + 1].copy == copy)
            ++last;
        return;
    }
    const auto sameDevice = [&](std::size_t position, int device) {
        return onsets[position].kind == Kind::Device && onsets[position].copy == device;
    };
    if (kind == Kind::Target || kind == Kind::Final)
    {
        if (begin > 0 && onsets[begin - 1].kind == Kind::Device)
        {
            const int device = onsets[begin - 1].copy;
            while (begin > 0 && sameDevice(begin - 1, device))
                --begin;
        }
        return;
    }
    if (kind != Kind::Device)
        return;
    const int device = onsets[index].copy;
    while (begin > 0 && sameDevice(begin - 1, device))
        --begin;
    while (last + 1 < onsets.size() && sameDevice(last + 1, device))
        ++last;
    if (last + 1 < onsets.size() && (onsets[last + 1].kind == Kind::Target || onsets[last + 1].kind == Kind::Final))
        ++last;
}

bool Builder::shiftUnit(std::size_t index, int direction, int reference) noexcept
{
    std::size_t begin = 0;
    std::size_t last = 0;
    unitBounds(index, begin, last);

    const int delta = direction * kOctave;
    for (std::size_t position = begin; position <= last; ++position)
    {
        const Onset& onset = onsets[position];
        if (onset.kind == Kind::Climax || !inRange(onset.pitch + delta))
            return false;
    }
    if (std::abs(onsets[index].pitch + delta - reference) >= std::abs(onsets[index].pitch - reference))
        return false;
    for (std::size_t position = begin; position <= last; ++position)
        onsets[position].pitch += delta;
    return true;
}

int Builder::fixedNeighbour(std::size_t index, int direction, int& freeBetween) const noexcept
{
    freeBetween = 0;
    for (auto position = static_cast<std::ptrdiff_t>(index) + direction;
         position >= 0 && position < static_cast<std::ptrdiff_t>(onsets.size()); position += direction)
    {
        const Onset& onset = onsets[static_cast<std::size_t>(position)];
        if (onset.kind != Kind::Free && onset.pitch >= 0)
            return static_cast<int>(position);
        ++freeBetween;
    }
    return -1;
}

bool Builder::reachableDevice(std::size_t first, const DevicePitches& pitches) const noexcept
{
    if (settings.leaps > 0.0f || pitches.size() == 0)
        return true;

    const auto reachable = [&](int pitch, int neighbour, int freeBetween) {
        return neighbour < 0 || std::abs(pitch - onsets[static_cast<std::size_t>(neighbour)].pitch) <=
                                    LineGenerator::kStepLimitWithoutLeaps * (freeBetween + 1);
    };
    for (std::size_t index = 1; index < pitches.size(); ++index)
        if (std::abs(pitches[index] - pitches[index - 1]) > LineGenerator::kStepLimitWithoutLeaps)
            return false;

    int freeBefore = 0;
    int freeAfter = 0;
    const std::size_t last = first + pitches.size() - 1;
    const int before = fixedNeighbour(first, -1, freeBefore);
    const int after = onsets[last].kind == Kind::Free ? fixedNeighbour(last, 1, freeAfter) : -1;
    return reachable(pitches[0], before, freeBefore) && reachable(pitches[pitches.size() - 1], after, freeAfter);
}

bool Builder::refitClimax(std::size_t index) noexcept
{
    Onset& climax = onsets[index];
    int freeBefore = 0;
    int freeAfter = 0;
    const int before = fixedNeighbour(index, -1, freeBefore);
    const int after = fixedNeighbour(index, 1, freeAfter);
    const auto reachable = [&](int pitch, int neighbour, int freeBetween) {
        return neighbour < 0 || std::abs(pitch - onsets[static_cast<std::size_t>(neighbour)].pitch) <=
                                    LineGenerator::kStepLimitWithoutLeaps * (freeBetween + 1);
    };

    int highestOther = low;
    if (settings.leaps > 0.0f)
        for (const Onset& onset : onsets)
            if (onset.kind != Kind::Free && &onset != &climax)
                highestOther = std::max(highestOther, onset.pitch);

    const PitchClassClasses& classes = classesAt(climax.ppq);
    for (int pitch = climax.pitch; pitch >= highestOther; --pitch)
    {
        const NoteClass noteClass = ChordScaleSelector::classOf(classes, pitch);
        const bool acceptable = noteClass == NoteClass::ChordTone || noteClass == NoteClass::GuideTone ||
                                noteClass == NoteClass::Tension;
        if (!acceptable || !reachable(pitch, before, freeBefore) || !reachable(pitch, after, freeAfter))
            continue;
        if (pitch == climax.pitch)
            return false;
        climax.pitch = pitch;
        int highestFixed = pitch;
        for (const Onset& onset : onsets)
            if (onset.kind != Kind::Free)
                highestFixed = std::max(highestFixed, onset.pitch);
        cap = highestFixed;
        return true;
    }
    return false;
}

void Builder::limitFixedLeaps() noexcept
{
    const int reach = settings.leaps > 0.0f ? kComfortableReach : LineGenerator::kStepLimitWithoutLeaps;
    for (int pass = 0; pass < kLeapRepairPasses; ++pass)
    {
        bool changed = false;
        for (std::size_t index = 0; index < onsets.size(); ++index)
        {
            if (onsets[index].kind == Kind::Free || onsets[index].pitch < 0)
                continue;
            int freeBetween = 0;
            const int previous = fixedNeighbour(index, -1, freeBetween);
            if (previous < 0)
                continue;

            const auto earlier = static_cast<std::size_t>(previous);
            const int move = onsets[index].pitch - onsets[earlier].pitch;
            if (std::abs(move) <= reach * (freeBetween + 1))
                continue;

            const int toward = move > 0 ? -1 : 1;
            if (onsets[index].kind == Kind::Climax)
                changed = refitClimax(index) || shiftUnit(earlier, -toward, onsets[index].pitch) || changed;
            else if (onsets[earlier].kind == Kind::Climax)
                changed = refitClimax(earlier) || shiftUnit(index, toward, onsets[earlier].pitch) || changed;
            else
                changed = shiftUnit(index, toward, onsets[earlier].pitch) ||
                          shiftUnit(earlier, -toward, onsets[index].pitch) || changed;
        }
        if (!changed)
            return;
    }
}

int Builder::fallbackPitch(double ppq, int previous, int aim, int endPitch, int remaining, bool stableOnly,
                           int previousInterval) noexcept
{
    const int limit = settings.leaps > 0.0f ? LineGenerator::kMaximumInterval : LineGenerator::kStepLimitWithoutLeaps;
    const std::uint16_t tones = pitchClassMask(chordAt(ppq));
    const std::uint16_t scaleTones = scaleAt(ppq).mask;
    const PitchClassClasses& classes = classesAt(ppq);
    const HarmonicContext& harmonic = contextAt(ppq);
    const std::uint16_t safe = stableOnly ? hardMaskAt(ppq) : safeMaskAt(ppq);
    const std::uint16_t guideTones = stableOnly ? harmonic.guideToneMask : std::uint16_t{0};
    const std::uint16_t stableTones = stableOnly
                                          ? static_cast<std::uint16_t>((harmonic.chordToneMask | guideTones) & safe)
                                          : std::uint16_t{0};
    const bool resolving = ChordScaleSelector::classOf(classesAt(ppq), previous) == NoteClass::Chromatic;
    const int reach = resolving ? 1 : limit;
    const auto isAllowed = [&](int pitch) {
        if (pitch < std::max(low, previous - reach) || pitch > std::min(cap, previous + reach) ||
            (endPitch >= 0 && std::abs(endPitch - pitch) > limit * remaining))
            return false;
        const int pitchClass = pitchClassOf(pitch);
        if ((resolving && pitch == previous) || ChordScaleSelector::classOf(classes, pitch) == NoteClass::Chromatic ||
            (safe >> pitchClass & 1u) == 0)
            return false;
        return !stableOnly || (stableTones >> pitchClass & 1u) != 0;
    };
    bool recoveryAvailable = false;
    if (stableOnly && std::abs(previousInterval) > kLeapRecoveryThreshold)
    {
        const int recoveryDirection = previousInterval > 0 ? -1 : 1;
        for (int distance = 1; distance <= kLeapRecoveryStep; ++distance)
            if (isAllowed(previous + recoveryDirection * distance))
            {
                recoveryAvailable = true;
                break;
            }
    }
    int best = -1;
    int bestScore = 0;
    for (int pitch = std::max(low, previous - reach); pitch <= std::min(cap, previous + reach); ++pitch)
    {
        if (!isAllowed(pitch))
            continue;
        const int move = pitch - previous;
        const int moveSize = std::abs(move);
        if (recoveryAvailable &&
            (moveSize < 1 || moveSize > kLeapRecoveryStep || (move > 0) == (previousInterval > 0)))
            continue;
        const int pitchClass = pitchClassOf(pitch);
        const int tier = (tones >> pitchClass & 1u) != 0 ? 0 : (scaleTones >> pitchClass & 1u) != 0 ? 1 : 2;
        const int score = tier * kFallbackTierWeight + std::abs(pitch - aim);
        if (best < 0 || score < bestScore)
        {
            best = pitch;
            bestScore = score;
        }
    }
    if (best >= 0)
        return best;
    if (stableOnly)
        return -1;
    const int nearest = MotifEngine::nearestInMask(aim, tones, low, cap);
    return nearest >= 0 ? nearest : centre;
}

void Builder::assignLines() noexcept
{
    LineParameters parameters;
    parameters.low = low;
    parameters.high = cap;
    parameters.creativity = static_cast<double>(settings.creativity);
    parameters.leaps = static_cast<double>(settings.leaps);
    parameters.tension = request.arcPlanning && settings.leaps > 0.0f
                             ? std::clamp(static_cast<double>(settings.tension) +
                                              static_cast<double>(arc.tension) - 0.5,
                                          0.0, 1.0)
                             : static_cast<double>(settings.tension);
    parameters.chromatic = static_cast<double>(settings.chromatic);
    parameters.chromaticFactor = static_cast<double>(style.chromaticFactor);
    parameters.costScale = IntensityArc::costScale(intensity);
    parameters.repeatedNotes = style.repeatedNotes;
    parameters.fourthReward = static_cast<double>(style.fourthReward);
    parameters.octaveLeaps = style.octaveLeaps;
    parameters.favouredReward = static_cast<double>(style.ninthReward);
    parameters.strict = settings.safety == ImprovSafety::Strict;

    Random lineRandom{Random::mix(seed, static_cast<std::uint64_t>(slot.index), kLineStream)};
    std::array<LineStep, kMaxLineSteps> steps{};
    std::array<int, kMaxLineSteps> pitches{};
    std::array<PitchClassClasses, kMaxLineSteps> lineClasses{};

    if (settings.safety == ImprovSafety::Free)
    {
        parameters.weights.harmonicFunction = 0.0;
        parameters.weights.chordGuideArrival = 0.0;
        parameters.weights.motifRelationship = 0.0;
        parameters.weights.registerPosition = 0.0;
        parameters.weights.tensionBudget = 0.0;

        std::size_t index = 0;
        while (index < onsets.size())
        {
            if (onsets[index].kind != Kind::Free)
            {
                ++index;
                continue;
            }

            std::size_t last = index;
            while (last + 1 < onsets.size() && onsets[last + 1].kind == Kind::Free)
                ++last;
            const std::size_t count = last - index + 1;

            LineContext legacyContext;
            legacyContext.startPitch = centre;
            if (index > 0)
            {
                legacyContext.startPitch = onsets[index - 1].pitch;
                legacyContext.startChromatic =
                    ChordScaleSelector::classOf(classesAt(onsets[index - 1].ppq), legacyContext.startPitch) ==
                    NoteClass::Chromatic;
                if (index > 1 && onsets[index - 2].pitch >= 0)
                    legacyContext.startInterval = legacyContext.startPitch - onsets[index - 2].pitch;
            }
            legacyContext.endPitch = last + 1 < onsets.size() ? onsets[last + 1].pitch : -1;

            for (std::size_t step = 0; step < count; ++step)
            {
                const Onset& onset = onsets[index + step];
                LineStep& current = steps[step];
                lineClasses[step] = classesAt(onset.ppq);
                current.classes = &lineClasses[step];
                current.preferredMask = preferredMaskAt(onset.ppq);
                current.hardMask = hardMaskAt(onset.ppq);
                current.strong = isStrong(onset.ppq);
                current.desired = desiredPitch(onset.ppq);
                current.favouredMask = style.ninthReward > 0.0f ? ninthMaskAt(onset.ppq) : std::uint16_t{0};
                const HarmonicContext& harmonic = contextAt(onset.ppq);
                if (harmonic.cadenceArrival && std::abs(onset.ppq - harmonic.chordStartPpq) <= kEpsilon)
                    current.resolutionArrivalMask =
                        static_cast<std::uint16_t>(harmonic.guideToneMask | harmonic.chordToneMask);
            }

            const bool found = line.generate(parameters, legacyContext, steps.data(), static_cast<int>(count),
                                             lineRandom, pitches.data());
            for (std::size_t step = 0; step < count; ++step)
            {
                Onset& onset = onsets[index + step];
                onset.line = true;
                if (found)
                {
                    onset.pitch = pitches[step];
                    continue;
                }
                const int previous = step == 0 ? legacyContext.startPitch : onsets[index + step - 1].pitch;
                const auto remaining = static_cast<int>(count - step);
                const int aim = legacyContext.endPitch >= 0
                                    ? previous + (legacyContext.endPitch - previous) / (remaining + 1)
                                    : previous;
                onset.pitch = fallbackPitch(onset.ppq, previous, aim, legacyContext.endPitch, remaining, false);
            }
            index = last + 1;
        }
        return;
    }

    parameters.weights.voiceLeading = 3.0;
    parameters.weights.motifRelationship *=
        std::clamp(static_cast<double>(settings.motif) + static_cast<double>(style.motifBias), 0.0, 1.0);
    LineContext context;
    context.startPitch = centre;

    for (std::size_t index = 0; index < onsets.size(); ++index)
    {
        const Onset& onset = onsets[index];
        LineStep& current = steps[index];
        lineClasses[index] = classesAt(onset.ppq);
        current.classes = &lineClasses[index];
        current.preferredMask = preferredMaskAt(onset.ppq);
        current.hardMask = hardMaskAt(onset.ppq);
        current.strong = isStrong(onset.ppq);
        current.desired = desiredPitch(onset.ppq);
        current.registerCentre = static_cast<double>(centre);
        current.favouredMask = style.ninthReward > 0.0f ? ninthMaskAt(onset.ppq) : std::uint16_t{0};
        current.fixedPitch = onset.kind == Kind::Free ? -1 : onset.pitch;
        const HarmonicContext& harmonic = contextAt(onset.ppq);
        const bool dominantFunction =
            harmonic.function.degree == 5 || harmonic.function.degree == 7 || harmonic.function.secondaryDominant ||
            harmonic.function.tritoneSubstitute || harmonic.function.backdoorDominant;
        current.functionToneMask = dominantFunction ? harmonic.guideToneMask : harmonic.chordToneMask;
        if (harmonic.hasPreviousChord && std::abs(onset.ppq - harmonic.chordStartPpq) <= kEpsilon)
            current.chordArrivalMask =
                static_cast<std::uint16_t>(harmonic.guideToneMask | harmonic.chordToneMask);
        if (harmonic.cadenceArrival && std::abs(onset.ppq - harmonic.chordStartPpq) <= kEpsilon)
            current.resolutionArrivalMask =
                static_cast<std::uint16_t>(harmonic.guideToneMask | harmonic.chordToneMask);
        if (onset.copy >= 0 && static_cast<std::size_t>(onset.copy) < copyMotifs.size() && onset.noteIndex >= 0 &&
            onset.noteIndex < copyMotifs[static_cast<std::size_t>(onset.copy)].count &&
            copyMotifs[static_cast<std::size_t>(onset.copy)].notes[static_cast<std::size_t>(onset.noteIndex)].free)
            current.motifPitch =
                copyPitchTargets[static_cast<std::size_t>(onset.copy)][static_cast<std::size_t>(onset.noteIndex)];
    }

    const bool found =
        line.generate(parameters, context, steps.data(), static_cast<int>(onsets.size()), lineRandom, pitches.data());
    int previous = context.startPitch;
    int previousInterval = 0;
    for (std::size_t index = 0; index < onsets.size(); ++index)
    {
        Onset& onset = onsets[index];
        if (onset.kind != Kind::Free)
        {
            previousInterval = onset.pitch - previous;
            previous = onset.pitch;
            continue;
        }

        onset.line = true;
        if (found)
        {
            onset.pitch = pitches[index];
            previousInterval = onset.pitch - previous;
            previous = onset.pitch;
            continue;
        }

        std::size_t nextFixed = index + 1;
        while (nextFixed < onsets.size() &&
               (onsets[nextFixed].kind == Kind::Free || onsets[nextFixed].pitch < 0))
            ++nextFixed;
        const int endPitch = nextFixed < onsets.size() ? onsets[nextFixed].pitch : -1;
        const int remaining = endPitch >= 0 ? static_cast<int>(nextFixed - index) : 1;
        const int aim = endPitch >= 0 ? previous + (endPitch - previous) / (remaining + 1) : previous;
        const int fallback = fallbackPitch(onset.ppq, previous, aim, endPitch, remaining, true, previousInterval);
        if (fallback < 0)
        {
            onset.rest = true;
            ++output.lineFallbackRests;
            continue;
        }
        onset.pitch = fallback;
        previousInterval = onset.pitch - previous;
        previous = onset.pitch;
    }
}
void Builder::writeNotes() noexcept
{
    output.notes.clear();
    const ArticulationMode mode =
        settings.articulation != ArticulationMode::Normal ? settings.articulation : style.articulation;
    const std::int64_t motifSource = request.arcPlanning
                                         ? floorDivide(slot.index, PhrasePlanner::kPhrasesPerArc)
                                         : slot.index / PhrasePlanner::kPhrasesPerFrame;
    const std::int64_t motifIdentity =
        ((motifSource % kMotifIdentityCount) + kMotifIdentityCount) % kMotifIdentityCount + 1;

    for (std::size_t index = 0; index < onsets.size(); ++index)
    {
        const Onset& onset = onsets[index];
        if (onset.rest)
            continue;
        PlannedNote note;
        note.ppq = onset.ppq;
        note.note = static_cast<std::uint8_t>(std::clamp(onset.pitch, 0, kHighestNote));
        const bool finalOnChange =
            onset.kind == Kind::Final &&
            std::abs(HarmonicContextBuilder::spanAt(*request.source, request.songPlan, onset.ppq).start -
                     onset.ppq) < kEpsilon;
        note.structural = onset.kind == Kind::Target || finalOnChange;
        note.finalNote = onset.kind == Kind::Final;
        note.line = onset.line;
        note.articulation = static_cast<std::uint8_t>(mode);
        note.motif = motifPhrase && onset.copy >= 0 ? static_cast<std::uint8_t>(motifIdentity) : 0;

        const float variationDraw = velocityRng.nextFloat();
        const float ghostDraw = velocityRng.nextFloat();
        const float ghostRoll = velocityRng.nextFloat();
        note.ghost = onset.line && !isStrong(onset.ppq) && onset.kind == Kind::Free &&
                     static_cast<double>(ghostRoll) < static_cast<double>(style.ghostProbability);

        double length = onset.duration;
        if (onset.kind == Kind::Final)
        {
            length = (anticipated ? soundingEnd : std::max(soundingEnd, releaseEnd)) - onset.ppq;
            if (anticipated)
                length += std::min(PhrasePlanner::kMinimumGapBeats, meter.barStart(slot.nextStartBar) - end);
        }
        else if (index + 1 < onsets.size())
        {
            const Onset& next = onsets[index + 1];
            const double gap = next.ppq - onset.ppq;
            const double afterGap = index + 2 < onsets.size() ? onsets[index + 2].ppq - next.ppq : 0.0;
            const bool contiguous = std::abs(gap - onset.duration) < kEpsilon;
            if (onset.tie || (mode == ArticulationMode::Legato && !contiguous))
                length = std::min(onset.duration, gap);
            else
            {
                length = ExpressionShaper::length(mode, onset.duration, gap, afterGap, next.pitch == onset.pitch);
                if (mode != ArticulationMode::Legato)
                    length = std::min(length, gap);
            }
        }
        else
        {
            length = onset.duration * ExpressionShaper::kNormalFactor;
        }
        note.length = std::max(static_cast<float>(length), kMinimumLength);
        if (safeActive)
            NoteSafetyGuard::clipAtChange(safety, note);

        VelocityInput input;
        input.intensity = intensity;
        input.arc = heightAt(onset.ppq);
        input.climax = onset.kind == Kind::Climax;
        input.accent = onset.accent;
        input.ghost = note.ghost;
        input.humanize = static_cast<double>(settings.humanize);
        input.dynamicRange = static_cast<double>(style.dynamicRange);
        input.variationDraw = variationDraw;
        input.ghostDraw = ghostDraw;
        int velocity = ExpressionShaper::velocity(input);
        if (onset.kind == Kind::Final)
            velocity -= kFinalReduction;
        if (onset.ppq < start - kEpsilon)
            velocity -= kPickupReduction;
        note.velocity = static_cast<std::uint8_t>(std::clamp(velocity, kLowestVelocity, kHighestVelocity));

        if (onset.kind == Kind::Climax)
            output.climaxIndex = static_cast<int>(index);
        output.notes.push_back(note);
    }
}

void Builder::build() noexcept
{
    output = PhrasePlan{};
    output.slot = slot;
    if (progression.slots.size() == 0)
        return;

    setup();
    if (end <= start + kEpsilon)
        return;
    if (settings.safety != ImprovSafety::Free)
    {
        safety.source = request.source;
        safety.songPlan = request.songPlan;
        safety.style = style.style;
        safety.safety = settings.safety;
        safety.low = settings.low;
        safety.high = settings.high;
        safety.meter = meter;
        safety.others = request.soundingNotes;
        safety.otherCount = request.soundingCount;
        safeActive = true;
    }
    addPickup();
    if (motifPhrase)
    {
        addMotifRhythm();
        normaliseOnsets();
    }
    else
        addRhythm();
    addStructuralOnsets();
    finishPhrase();
    assignPitches();

    output.startPpq = start;
    output.endPpq = end;
    output.nextStartPpq = meter.barStart(slot.nextStartBar);
    output.contour = contour;
    output.pickupEighths = pickupEighths;
    writeNotes();
    output.valid = true;
}
}

namespace
{
thread_local const TimelineIndex* activeTimeline = nullptr;
}

TimelineIndex::TimelineIndex(const Progression& source) noexcept
    : progression(&source), previous(activeTimeline)
{
    double total = 0.0;
    for (std::size_t index = 0; index < source.slots.size(); ++index)
    {
        total += static_cast<double>(source.slots[index].lengthInBeats);
        ends[index] = total;
    }
    activeTimeline = this;
}

TimelineIndex::~TimelineIndex()
{
    activeTimeline = previous;
}

ChordSpan TimelineIndex::at(double ppq) const noexcept
{
    ChordSpan span;
    const std::size_t count = progression->slots.size();
    const double length = count == 0 ? 0.0 : ends[count - 1];
    if (length <= 0.0)
        return span;

    const double cycle = std::floor(ppq / length);
    const double within = ppq - cycle * length;
    const auto found = std::upper_bound(ends.begin(), ends.begin() + static_cast<std::ptrdiff_t>(count - 1), within);
    const auto index = static_cast<std::size_t>(found - ends.begin());
    span.index = static_cast<int>(index);
    span.start = cycle * length + (index == 0 ? 0.0 : ends[index - 1]);
    span.end = cycle * length + ends[index];
    span.cycle = static_cast<std::int64_t>(cycle);
    return span;
}

double ProgressionTimeline::loopLength(const Progression& progression) noexcept
{
    double total = 0.0;
    for (const ChordSlot& slot : progression.slots)
        total += static_cast<double>(slot.lengthInBeats);
    return total;
}

ChordSpan ProgressionTimeline::at(const Progression& progression, double ppq) noexcept
{
    if (activeTimeline != nullptr && activeTimeline->covers(progression))
        return activeTimeline->at(ppq);

    ChordSpan span;
    const double length = loopLength(progression);
    if (progression.slots.size() == 0 || length <= 0.0)
        return span;

    const double cycle = std::floor(ppq / length);
    const double within = ppq - cycle * length;
    double begin = 0.0;
    for (std::size_t index = 0; index < progression.slots.size(); ++index)
    {
        const double finish = begin + static_cast<double>(progression.slots[index].lengthInBeats);
        if (within < finish || index + 1 == progression.slots.size())
        {
            span.index = static_cast<int>(index);
            span.start = cycle * length + begin;
            span.end = cycle * length + finish;
            span.cycle = static_cast<std::int64_t>(cycle);
            return span;
        }
        begin = finish;
    }
    return span;
}

double PhrasePlanner::contourHeight(Contour contour, double progress) noexcept
{
    const double u = std::clamp(progress, 0.0, 1.0);
    const double arch = 4.0 * u * (1.0 - u);
    switch (contour)
    {
    case Contour::Arch:
        return arch;
    case Contour::InvertedArch:
        return 1.0 - arch;
    case Contour::Ascending:
        return u;
    case Contour::Descending:
        return 1.0 - u;
    case Contour::Wave:
        return 0.5 + 0.5 * std::sin(2.0 * kPi * kWaveCycles * u);
    case Contour::Plateau:
        break;
    }
    return kPlateauHeight;
}

PhraseSlot PhrasePlanner::slotAt(const ImprovSettings& settings, std::int64_t bar) noexcept
{
    const double barBeats = settings.meter.beatsPerBar();
    const std::int64_t frame = floorDivide(bar, kFrameBars);
    const std::int64_t anchor = frame * kFrameBars;
    const std::int64_t frameEnd = anchor + kFrameBars;
    std::int64_t start = anchor;
    PhraseSlot slot;
    for (std::int64_t position = 0; position < kPhrasesPerFrame; ++position)
    {
        int length = lengthFor(settings, frame, position, start);
        length = static_cast<int>(std::min<std::int64_t>(length, frameEnd - start));
        const double gap = gapBeats(settings, length);
        const auto gapBars = static_cast<std::int64_t>(std::ceil(gap / barBeats - kEpsilon));
        const std::int64_t next = std::min(start + length + gapBars, frameEnd);

        slot = PhraseSlot{frame * kPhrasesPerFrame + position, start, next, length};
        if (bar < next)
            return slot;
        start = next;
        if (start >= frameEnd)
            break;
    }
    return slot;
}

double PhrasePlanner::gapBeats(const ImprovSettings& settings, int lengthBars) noexcept
{
    const double rest = std::clamp(static_cast<double>(settings.rest), 0.0, kMaximumRest);
    if (rest <= 0.0)
        return 0.0;
    const double phraseBeats = static_cast<double>(lengthBars) * settings.meter.beatsPerBar();
    return std::max(kMinimumGapBeats, rest / (1.0 - rest) * phraseBeats);
}

PhraseArcPlan PhrasePlanner::arcFor(std::int64_t phraseIndex) noexcept
{
    const std::int64_t arcIndex = floorDivide(phraseIndex, kPhrasesPerArc);
    const auto position = static_cast<std::size_t>(phraseIndex - arcIndex * kPhrasesPerArc);
    return {arcIndex, static_cast<std::uint8_t>(position), kPhraseGoals[position],
            kArcIntensity[position], kArcDensity[position], kArcTension[position]};
}

PhraseSlot PhrasePlanner::slotContaining(const ImprovSettings& settings, double ppq) noexcept
{
    return slotAt(settings, settings.meter.barIndex(ppq));
}

PhraseSlot PhrasePlanner::slotAfter(const ImprovSettings& settings, const PhraseSlot& slot) noexcept
{
    return slotAt(settings, slot.nextStartBar);
}

void PhrasePlanner::plan(const PhraseRequest& request, const PhraseSlot& slot, PhrasePlan& output) noexcept
{
    output = PhrasePlan{};
    output.slot = slot;
    if (request.source == nullptr)
        return;

    const TimelineIndex timeline{request.source->progression};
    Builder builder{request, slot, output};
    builder.build();
    if (!output.valid || request.settings.safety == ImprovSafety::Free)
        return;
    SafetyContext& context = builder.guardContext();
    const SafetyStats stats = NoteSafetyGuard::apply(context, output);
    output.repairs = stats.repairs;
    output.restsInserted = stats.restsInserted;
    output.repairsByFailure = stats.repairsByFailure;
    output.restsByFailure = stats.restsByFailure;
    output.clashesByPart = stats.clashesByPart;
}

void PhrasePlanner::reset() noexcept
{
    current = PhrasePlan{};
    upcoming = PhrasePlan{};
    hasKey = false;
    plans = 0;
}

void PhrasePlanner::prepare(const PhraseRequest& request, double ppqStart, double ppqEnd) noexcept
{
    if (request.source == nullptr)
        return;

    const PlanKey wanted{request.settings, request.style, request.source->progression.revision, request.source,
                         request.songPlan, request.songRevision, request.soundingNotes, request.soundingCount,
                         request.arcPlanning};
    if (!hasKey || !(key == wanted))
    {
        reset();
        key = wanted;
        hasKey = true;
    }

    const PhraseSlot slot = slotContaining(request.settings, ppqStart);
    if (!current.valid || current.slot.index != slot.index)
    {
        if (upcoming.valid && upcoming.slot.index == slot.index)
        {
            current = upcoming;
        }
        else
        {
            plan(request, slot, current);
            ++plans;
        }
        upcoming = PhrasePlan{};
    }

    const double barBeats = request.settings.meter.beatsPerBar();
    if (!upcoming.valid && ppqEnd >= current.nextStartPpq - barBeats)
    {
        plan(request, slotAfter(request.settings, current.slot), upcoming);
        ++plans;
    }
}
}
