#include "Core/Improv/PhrasePlanner.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Core/Random.h"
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
constexpr int kMaximumSpans = 64;
constexpr int kMaximumTimes = 64;

constexpr std::uint64_t kLengthStream = 0x4c454e;
constexpr std::uint64_t kPhraseStream = 0x504852;
constexpr std::uint64_t kVelocityStream = 0x56454c;

constexpr double kIntensityBase = 0.5;
constexpr double kContourBase = 0.75;
constexpr double kContourRange = 0.5;
constexpr double kBandCentreBase = 0.35;
constexpr double kBandCentreRange = 0.3;
constexpr double kPlateauHeight = 0.65;
constexpr double kWaveCycles = 1.5;
constexpr std::array<double, kContourCount> kPeakPositions{0.5, 0.1, 0.9, 0.1, 0.17, 0.5};

constexpr double kEnclosureProbability = 0.4;
constexpr int kVelocityFloor = 40;
constexpr double kVelocityRange = 80.0;
constexpr int kVelocitySpread = 6;
constexpr int kClimaxBoost = 14;
constexpr int kFinalReduction = 4;
constexpr int kPickupReduction = 8;
constexpr int kLowestVelocity = 1;
constexpr int kHighestVelocity = 127;
constexpr float kMinimumLength = 1.0f / 24.0f;
constexpr double kBeatsPerTick = 1.0 / kTicksPerBeat;

constexpr double kStrongWeight = 0.8;
constexpr double kStrongGuide = 1.0;
constexpr double kStrongChord = 0.9;
constexpr double kStrongTension = 0.35;
constexpr double kStrongPassing = 0.25;
constexpr double kStrongAvoid = 0.03;
constexpr double kStrongBlue = 0.5;
constexpr double kStrongChromatic = 0.02;
constexpr double kWeakGuide = 0.5;
constexpr double kWeakChord = 0.5;
constexpr double kWeakTension = 0.5;
constexpr double kWeakPassing = 1.0;
constexpr double kWeakAvoid = 0.3;
constexpr double kWeakBlue = 0.6;
constexpr double kWeakChromatic = 0.25;
constexpr double kMotionStiffness = 0.15;
constexpr double kRepeatFactor = 0.3;
constexpr double kHeightScale = 5.0;
constexpr double kTargetScale = 8.0;
constexpr double kTargetFloor = 0.6;
constexpr double kTargetShare = 0.4;
constexpr int kBandMargin = 3;

std::int64_t floorDivide(std::int64_t value, std::int64_t divisor) noexcept
{
    std::int64_t quotient = value / divisor;
    if (value % divisor != 0 && (value < 0) != (divisor < 0))
        --quotient;
    return quotient;
}

int lengthFor(const ImprovSettings& settings, std::int64_t frame, std::int64_t position) noexcept
{
    Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(frame),
                              static_cast<std::uint64_t>(position) * 2 + kLengthStream)};
    const double draw = static_cast<double>(random.nextFloat());
    int bars = settings.phraseBars;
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

int pickupOf(const PhraseRequest& request, const PhraseSlot& slot) noexcept
{
    Random random{Random::mix(request.settings.seed, static_cast<std::uint64_t>(slot.index), kPhraseStream)};
    drawContour(random, request.style.contourWeights);
    return drawPickup(random, request.style.pickupProbability);
}

enum class Kind : std::uint8_t
{
    Free,
    Target,
    Climax,
    Approach,
    Final
};

struct Onset
{
    double ppq = 0.0;
    double duration = 0.0;
    bool tie = false;
    Kind kind = Kind::Free;
    int pitch = -1;
};

class Builder
{
public:
    Builder(const PhraseRequest& newRequest, const PhraseSlot& newSlot, PhrasePlan& newOutput) noexcept
        : request(newRequest), settings(newRequest.settings), progression(newRequest.source->progression),
          analysis(newRequest.source->analysis), slot(newSlot), output(newOutput),
          meter(newRequest.settings.meter), rng(0), velocityRng(0)
    {
    }

    void build() noexcept;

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
    void assignApproaches() noexcept;
    void assignFreeNotes() noexcept;
    void writeNotes() noexcept;

    Onset* insertOnset(double ppq) noexcept;
    void removeAfter(double limit) noexcept;
    int onsetIndexAt(double ppq) const noexcept;
    const PitchClassClasses& classesAt(double ppq) noexcept;
    Chord chordAt(double ppq) const noexcept;
    double heightAt(double ppq) const noexcept;
    double desiredPitch(double ppq) const noexcept;
    int nearestPitch(int pitchClass, double desired) const noexcept;
    int nextFixedPitch(std::size_t index) const noexcept;
    bool inRange(int pitch) const noexcept { return pitch >= low && pitch <= cap; }

    const PhraseRequest& request;
    const ImprovSettings& settings;
    const Progression& progression;
    const HarmonicAnalysis& analysis;
    PhraseSlot slot;
    PhrasePlan& output;
    Meter meter;
    Random rng;
    Random velocityRng;

    FixedVector<Onset, kMaxPhraseNotes> onsets;
    std::array<PitchClassClasses, kMaxChords> classCache{};
    std::array<bool, kMaxChords> classReady{};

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
};

Chord Builder::chordAt(double ppq) const noexcept
{
    const ChordSpan span = ProgressionTimeline::at(progression, ppq);
    return progression.slots[static_cast<std::size_t>(span.index)].chord;
}

const PitchClassClasses& Builder::classesAt(double ppq) noexcept
{
    const ChordSpan span = ProgressionTimeline::at(progression, ppq);
    const auto index = static_cast<std::size_t>(span.index);
    if (!classReady[index])
    {
        const Chord& chord = progression.slots[index].chord;
        const ChordFunction& function = analysis.functions[index];
        const Chord* target = function.resolvesTo >= 0
                                  ? &progression.slots[static_cast<std::size_t>(function.resolvesTo)].chord
                                  : nullptr;
        classCache[index] = ChordScaleSelector::classify(
            chord, ChordScaleSelector::select(chord, function, analysis.keys[index], target));
        classReady[index] = true;
    }
    return classCache[index];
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
    rng = Random{Random::mix(settings.seed, static_cast<std::uint64_t>(slot.index), kPhraseStream)};
    velocityRng = Random{Random::mix(settings.seed, static_cast<std::uint64_t>(slot.index), kVelocityStream)};

    contour = drawContour(rng, request.style.contourWeights);
    pickupEighths = drawPickup(rng, request.style.pickupProbability);

    const bool hasGap = slot.nextStartBar > slot.startBar + slot.lengthBars;
    const int nextPickup = hasGap ? 0 : pickupOf(request, PhrasePlanner::slotAfter(settings, slot));
    soundingEnd = end - static_cast<double>(nextPickup) * PhrasePlanner::kEighthBeats;
    anticipationAllowed = hasGap || nextPickup == 0;

    low = std::clamp(settings.low, 0, kHighestNote);
    high = std::clamp(settings.high, low + kOctave, kHighestNote);
    const double intensity = std::clamp(request.intensity, 0.0, 1.0);
    const double middle = static_cast<double>(low) +
                          static_cast<double>(high - low) * (kBandCentreBase + kBandCentreRange * intensity);
    const int widthSpan = std::max(0, request.style.bandWidthMaximum - request.style.bandWidthMinimum);
    const int width = request.style.bandWidthMinimum + rng.nextInt(widthSpan + 1);
    centre = static_cast<int>(std::lround(middle));
    bandLow = std::clamp(centre - width / 2, low, high);
    bandHigh = std::clamp(centre + (width + 1) / 2, low, high);
    cap = std::max(std::min(bandHigh, high), low + kOctave - 1);
    previousTarget = centre;
}

void Builder::addPickup() noexcept
{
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
    sequencer.begin();
    const double intensityFactor = kIntensityBase + std::clamp(request.intensity, 0.0, 1.0);
    const double length = end - start;

    for (std::int64_t beat = 0; start + static_cast<double>(beat) < end - kEpsilon;)
    {
        if (onsets.size() >= static_cast<std::size_t>(PhrasePlanner::kRhythmNoteLimit))
            break;

        const double beatStart = start + static_cast<double>(beat);
        const double height = PhrasePlanner::contourHeight(contour, (beatStart - start) / length);
        const double target = RhythmVocabulary::targetDensity(static_cast<double>(settings.density), intensityFactor,
                                                              kContourBase + kContourRange * height);
        RhythmRequest rhythm;
        rhythm.density = target;
        rhythm.syncopation = RhythmVocabulary::syncopationTarget(static_cast<double>(settings.syncopation), target);
        rhythm.variety = settings.rhythmVariety;
        rhythm.rate = settings.rate;
        rhythm.style = request.style.rhythm;
        rhythm.seed = settings.seed;
        rhythm.phraseIndex = slot.index;
        rhythm.beatIndex = beat;

        const RhythmCell& cell = RhythmVocabulary::cell(sequencer.next(rhythm));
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
            onsets.push_back(onset);
        }
        beat += cell.span;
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

    ChordSpan span = ProgressionTimeline::at(progression, start);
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
        span = ProgressionTimeline::at(progression, span.end + kEpsilon);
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
    const double chordAtEnd = ProgressionTimeline::at(progression, end - kEpsilon).end;
    const bool changesAtEnd = std::abs(chordAtEnd - end) < kEpsilon;
    anticipated = changesAtEnd && anticipationAllowed &&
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
        if (onset.kind != Kind::Free || onset.ppq < start - kEpsilon)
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
    for (Onset& onset : onsets)
    {
        if (onset.kind != Kind::Final)
            continue;

        const Chord chord = anticipated ? chordAt(end + kEpsilon) : chordAt(onset.ppq);
        const std::uint8_t third = requiredTones(chord)[0];
        const int fifth = (chord.quality == ChordQuality::Diminished || chord.quality == ChordQuality::HalfDiminished ||
                           chord.quality == ChordQuality::Diminished7)
                              ? pitchClassOf(chord.root + 6)
                              : pitchClassOf(chord.root + 7);
        const std::array<int, 3> candidates{chord.root, third, fifth};

        const auto& weights = request.style.finalToneWeights;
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

int Builder::nextFixedPitch(std::size_t index) const noexcept
{
    for (std::size_t later = index + 1; later < onsets.size(); ++later)
        if (onsets[later].kind != Kind::Free && onsets[later].kind != Kind::Approach && onsets[later].pitch >= 0)
            return onsets[later].pitch;
    return -1;
}

void Builder::assignApproaches() noexcept
{
    if (!settings.approach)
        return;

    for (std::size_t index = 1; index < onsets.size(); ++index)
    {
        const Onset& target = onsets[index];
        if (target.kind != Kind::Target || target.pitch < 0 || target.ppq <= start + kEpsilon)
            continue;

        Onset& before = onsets[index - 1];
        if (before.kind != Kind::Free || before.ppq < target.ppq - PhrasePlanner::kApproachWindowBeats - kEpsilon)
            continue;

        const bool belowFirst = rng.nextInt(2) == 0;
        const int below = target.pitch - 1;
        const int above = target.pitch + 1;
        const bool canBelow = inRange(below);
        const bool canAbove = inRange(above);
        if (!canBelow && !canAbove)
            continue;

        const bool enclosure = canBelow && canAbove && index >= 2 && onsets[index - 2].kind == Kind::Free &&
                               target.ppq - onsets[index - 2].ppq <= PhrasePlanner::kApproachWindowBeats + 1.0 &&
                               static_cast<double>(rng.nextFloat()) < kEnclosureProbability;
        if (enclosure)
        {
            onsets[index - 2].kind = Kind::Approach;
            onsets[index - 2].pitch = above;
            before.kind = Kind::Approach;
            before.pitch = below;
            continue;
        }

        const bool useBelow = canBelow && (belowFirst || !canAbove);
        before.kind = Kind::Approach;
        before.pitch = useBelow ? below : above;
    }
}

void Builder::assignFreeNotes() noexcept
{
    const double tension = std::clamp(static_cast<double>(settings.tension), 0.0, 1.0);
    const double chromatic = std::clamp(static_cast<double>(settings.chromatic), 0.0, 1.0);
    const int windowLow = std::max(low, bandLow - kBandMargin);
    const int windowHigh = std::min(cap, bandHigh + kBandMargin);

    const int firstPitch = std::min(windowLow, cap);
    const int lastPitch = std::max(firstPitch, windowHigh);

    int previous = centre;
    for (std::size_t index = 0; index < onsets.size(); ++index)
    {
        Onset& onset = onsets[index];
        if (onset.pitch >= 0)
        {
            previous = onset.pitch;
            continue;
        }

        const PitchClassClasses& classes = classesAt(onset.ppq);
        const bool strong = meter.metricWeight(onset.ppq) >= kStrongWeight;
        const double desired = desiredPitch(onset.ppq);
        const int upcoming = nextFixedPitch(index);

        std::array<double, kHighestNote + 1> weights{};
        double total = 0.0;
        for (int pitch = firstPitch; pitch <= lastPitch && pitch <= cap; ++pitch)
        {
            double weight = 0.0;
            switch (ChordScaleSelector::classOf(classes, pitch))
            {
            case NoteClass::GuideTone:
                weight = strong ? kStrongGuide : kWeakGuide;
                break;
            case NoteClass::ChordTone:
                weight = strong ? kStrongChord : kWeakChord;
                break;
            case NoteClass::Tension:
                weight = (strong ? kStrongTension : kWeakTension) * 2.0 * tension;
                break;
            case NoteClass::Passing:
                weight = strong ? kStrongPassing : kWeakPassing;
                break;
            case NoteClass::Avoid:
                weight = strong ? kStrongAvoid : kWeakAvoid;
                break;
            case NoteClass::Blue:
                weight = strong ? kStrongBlue : kWeakBlue;
                break;
            case NoteClass::Chromatic:
                weight = (strong ? kStrongChromatic : kWeakChromatic) * chromatic;
                break;
            }

            const double motion = static_cast<double>(pitch - previous);
            weight /= 1.0 + motion * motion * kMotionStiffness;
            if (pitch == previous)
                weight *= kRepeatFactor;
            weight /= 1.0 + std::abs(static_cast<double>(pitch) - desired) / kHeightScale;
            if (upcoming >= 0)
                weight *= kTargetFloor + kTargetShare / (1.0 + std::abs(static_cast<double>(pitch - upcoming)) / kTargetScale);

            weights[static_cast<std::size_t>(pitch)] = weight;
            total += weight;
        }

        int chosen = -1;
        if (total > 0.0)
        {
            const double threshold = static_cast<double>(rng.nextFloat()) * total;
            double accumulated = 0.0;
            for (int pitch = low; pitch <= cap; ++pitch)
            {
                const double weight = weights[static_cast<std::size_t>(pitch)];
                if (weight <= 0.0)
                    continue;
                chosen = pitch;
                accumulated += weight;
                if (threshold < accumulated)
                    break;
            }
        }
        if (chosen < 0)
            chosen = std::clamp(previous, low, cap);

        onset.pitch = chosen;
        previous = chosen;
    }
}

void Builder::assignPitches() noexcept
{
    assignClimax();
    assignTargets();
    assignFinal();
    assignApproaches();
    assignFreeNotes();
}

void Builder::writeNotes() noexcept
{
    output.notes.clear();
    for (std::size_t index = 0; index < onsets.size(); ++index)
    {
        const Onset& onset = onsets[index];
        PlannedNote note;
        note.ppq = onset.ppq;
        note.note = static_cast<std::uint8_t>(std::clamp(onset.pitch, 0, kHighestNote));
        note.structural = onset.kind == Kind::Target;

        double length = onset.tie ? onset.duration : onset.duration * static_cast<double>(settings.gate);
        if (onset.kind == Kind::Final)
        {
            length = soundingEnd - onset.ppq;
            if (anticipated)
                length += std::min(PhrasePlanner::kMinimumGapBeats,
                                   static_cast<double>(slot.nextStartBar - slot.startBar - slot.lengthBars) * barBeats);
        }
        else if (index + 1 < onsets.size())
        {
            length = std::min(length, onsets[index + 1].ppq - onset.ppq);
        }
        note.length = std::max(static_cast<float>(length), kMinimumLength);

        const int variation = velocityRng.nextInt(2 * kVelocitySpread + 1) - kVelocitySpread;
        int velocity = static_cast<int>(std::lround(kVelocityFloor + kVelocityRange * meter.metricWeight(onset.ppq))) +
                       variation;
        if (onset.kind == Kind::Climax)
            velocity += kClimaxBoost;
        else if (onset.kind == Kind::Final)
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
    addPickup();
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

double ProgressionTimeline::loopLength(const Progression& progression) noexcept
{
    double total = 0.0;
    for (const ChordSlot& slot : progression.slots)
        total += static_cast<double>(slot.lengthInBeats);
    return total;
}

ChordSpan ProgressionTimeline::at(const Progression& progression, double ppq) noexcept
{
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
    const double rest = std::clamp(static_cast<double>(settings.rest), 0.0, 0.75);

    std::int64_t start = anchor;
    PhraseSlot slot;
    for (std::int64_t position = 0; position < kPhrasesPerFrame; ++position)
    {
        int length = lengthFor(settings, frame, position);
        length = static_cast<int>(std::min<std::int64_t>(length, frameEnd - start));
        const double gap = rest > 0.0 ? std::max(kMinimumGapBeats, rest * static_cast<double>(length) * barBeats) : 0.0;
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

    Builder builder{request, slot, output};
    builder.build();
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

    const PlanKey wanted{request.settings, request.style, request.intensity,
                         request.source->progression.revision, request.source};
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
