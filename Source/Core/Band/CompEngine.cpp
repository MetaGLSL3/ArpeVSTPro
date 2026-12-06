#include "Core/Band/CompEngine.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>

#include "Core/Harmony/VoiceLeader.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Random.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/ChordQuality.h"

namespace arpe
{
namespace
{
constexpr std::uint64_t kCompStream = 0x434f4d50;
constexpr int kHighestNote = 127;
constexpr int kOctave = 12;
constexpr int kNoInterval = -1;
constexpr int kLowestShift = -2;
constexpr int kHighestShift = 10;
constexpr int kDroppedFromTop = 2;
constexpr int kQuartalSize = 4;
constexpr float kUnplaceable = std::numeric_limits<float>::infinity();
constexpr double kTimeEpsilon = 1.0e-6;
constexpr double kEighth = 0.5;
constexpr float kThresholdEpsilon = 1.0e-4f;

constexpr std::array<int, 2> kThirds{4, 3};
constexpr std::array<int, 2> kSuspensions{5, 2};
constexpr std::array<int, 3> kFifths{7, 6, 8};
constexpr std::array<int, 3> kSevenths{10, 11, 9};
constexpr std::array<int, 3> kNinths{2, 1, 3};
constexpr std::array<int, 4> kQuartalSteps{5, 6, 4, 3};
constexpr int kSixth = 9;

struct Hit
{
    double beat;
    double length;
    float threshold;
    int velocity;
};

constexpr int kMaxHits = 16;
constexpr int kEighthsPerBar = 8;
using HitList = FixedVector<Hit, kMaxHits>;

constexpr int kCellCount = 4;

CompChord makeChord(std::initializer_list<int> pitches) noexcept
{
    CompChord chord;
    for (const int pitch : pitches)
        chord.push_back(pitch);
    return chord;
}

int pitchClassOf(int value) noexcept
{
    return ((value % kPitchClasses) + kPitchClasses) % kPitchClasses;
}

bool contains(std::uint16_t mask, int interval) noexcept
{
    return ((mask >> pitchClassOf(interval)) & 1u) != 0;
}

std::uint16_t toneIntervals(const Chord& chord) noexcept
{
    const ChordQualityDefinition& definition = definitionOf(chord.quality);
    std::uint16_t mask = 0;
    for (std::size_t index = 0; index < definition.toneCount; ++index)
        mask = static_cast<std::uint16_t>(mask | (1u << pitchClassOf(definition.tones[index])));
    return mask;
}

template <std::size_t Size> int firstIn(std::uint16_t mask, const std::array<int, Size>& options) noexcept
{
    for (const int option : options)
        if (contains(mask, option))
            return option;
    return kNoInterval;
}

struct ChordIntervals
{
    int third;
    int fifth;
    int seventh;
    int ninth;
};

ChordIntervals intervalsOf(const Chord& chord) noexcept
{
    const std::uint16_t tones = toneIntervals(chord);
    const std::uint16_t colours = static_cast<std::uint16_t>(tones | definitionOf(chord.quality).tensionMask);
    ChordIntervals result{};
    result.third = firstIn(tones, kThirds);
    if (result.third == kNoInterval)
        result.third = firstIn(tones, kSuspensions);
    result.fifth = firstIn(tones, kFifths);
    if (result.fifth == kNoInterval)
        result.fifth = kFifths[0];
    result.seventh = firstIn(tones, kSevenths);
    if (result.seventh == kNoInterval)
        result.seventh = contains(colours, kSixth) ? kSixth : kOctave;
    result.ninth = firstIn(colours, kNinths);
    if (result.ninth == kNoInterval)
        result.ninth = 0;
    return result;
}

void sortAscending(CompChord& chord) noexcept
{
    std::sort(chord.begin(), chord.end());
}

CompChord closeShape(const Chord& chord) noexcept
{
    const ChordIntervals intervals = intervalsOf(chord);
    return makeChord({0, intervals.third, intervals.fifth, intervals.seventh});
}

CompChord dropSecond(CompChord shape) noexcept
{
    sortAscending(shape);
    if (shape.size() >= static_cast<std::size_t>(kDroppedFromTop))
        shape[shape.size() - kDroppedFromTop] -= kOctave;
    sortAscending(shape);
    return shape;
}

CompChord quartalShape(const Chord& chord) noexcept
{
    const ChordIntervals intervals = intervalsOf(chord);
    const std::uint16_t allowed = static_cast<std::uint16_t>(
        (toneIntervals(chord) | definitionOf(chord.quality).tensionMask) & ~definitionOf(chord.quality).avoidMask);
    CompChord shape;
    shape.push_back(isMinorType(chord.quality) ? 0 : intervals.third);
    while (shape.size() < static_cast<std::size_t>(kQuartalSize))
    {
        const int previous = shape[shape.size() - 1];
        int next = kNoInterval;
        for (const int step : kQuartalSteps)
        {
            const int candidate = previous + step;
            const bool used = std::any_of(shape.begin(), shape.end(), [&](int interval) {
                return pitchClassOf(interval) == pitchClassOf(candidate);
            });
            if (contains(allowed, candidate) && !used)
            {
                next = candidate;
                break;
            }
        }
        if (next == kNoInterval)
            break;
        shape.push_back(next);
    }
    return shape;
}

CompChord rotate(const CompChord& shape, std::size_t first) noexcept
{
    CompChord rotated;
    for (std::size_t index = 0; index < shape.size(); ++index)
    {
        const std::size_t source = (first + index) % shape.size();
        rotated.push_back(shape[source] + (source < first ? kOctave : 0));
    }
    sortAscending(rotated);
    return rotated;
}

using ShapeSet = FixedVector<CompChord, kMaxCompVoices>;

ShapeSet shapesOf(const Chord& chord, CompVoicing type) noexcept
{
    ShapeSet shapes;
    const bool dropped = type == CompVoicing::Drop2;
    const CompChord base = dropped ? closeShape(chord) : CompEngine::structure(chord, type);
    for (std::size_t first = 0; first < base.size(); ++first)
    {
        const CompChord rotated = rotate(base, first);
        shapes.push_back(dropped ? dropSecond(rotated) : rotated);
    }
    return shapes;
}

bool fits(const CompChord& chord, int low, int high) noexcept
{
    return std::all_of(chord.begin(), chord.end(), [&](int pitch) { return pitch >= low && pitch <= high; });
}

CompChord transposed(const CompChord& shape, int root, int shift) noexcept
{
    CompChord result;
    for (const int interval : shape)
        result.push_back(root + interval + shift * kOctave);
    return result;
}

CompChord folded(CompChord chord, int low, int high) noexcept
{
    for (int& pitch : chord)
    {
        while (pitch > high)
            pitch -= kOctave;
        while (pitch < low)
            pitch += kOctave;
    }
    sortAscending(chord);
    return chord;
}

float nearestCost(const CompChord& previous, const CompChord& target) noexcept
{
    float cost = 0.0f;
    for (const int pitch : target)
    {
        int nearest = kOctave * kOctave;
        for (const int source : previous)
            nearest = std::min(nearest, std::abs(pitch - source));
        cost += static_cast<float>(nearest);
    }
    return cost;
}

float transitionCost(const CompChord& previous, const Chord& from, const Chord& to, const CompChord& target, int low,
                     int high) noexcept
{
    if (previous.size() != target.size())
        return nearestCost(previous, target);
    VoiceLeadingRequest request{};
    for (const int pitch : previous)
        request.source.push_back(pitch);
    request.from = from;
    request.to = to;
    request.low = low;
    request.high = high;
    request.mode = LeadingMode::ResolutionRules;
    request.temperature = 1.0f;
    request.seed = 1;
    Voicing voicing;
    for (const int pitch : target)
        voicing.push_back(pitch);
    return VoiceLeader::transitionCost(request, voicing);
}

void addHits(HitList& hits, std::initializer_list<Hit> list) noexcept
{
    for (const Hit& hit : list)
        hits.push_back(hit);
}

HitList hitsOf(CompPattern pattern, Random& random) noexcept
{
    HitList hits;
    switch (pattern)
    {
    case CompPattern::Charleston:
        addHits(hits, {{0.0, 1.0, 0.0f, CompEngine::kCoreVelocity},
                       {1.5, 1.0, 0.0f, CompEngine::kCoreVelocity},
                       {3.5, 0.5, 0.7f, CompEngine::kLightVelocity}});
        break;
    case CompPattern::SwingComp:
        switch (random.nextInt(kCellCount))
        {
        case 0:
            addHits(hits, {{0.0, 0.75, 0.0f, CompEngine::kCoreVelocity}, {2.5, 0.5, 0.4f, CompEngine::kLightVelocity}});
            break;
        case 1:
            addHits(hits, {{1.5, 0.5, 0.0f, CompEngine::kCoreVelocity}, {3.5, 0.5, 0.3f, CompEngine::kLightVelocity}});
            break;
        case 2:
            addHits(hits, {{1.0, 0.75, 0.0f, CompEngine::kCoreVelocity},
                           {2.5, 0.5, 0.5f, CompEngine::kLightVelocity},
                           {3.5, 0.5, 0.6f, CompEngine::kLightVelocity}});
            break;
        default:
            addHits(hits, {{0.0, 0.5, 0.0f, CompEngine::kCoreVelocity},
                           {1.5, 0.5, 0.5f, CompEngine::kLightVelocity},
                           {3.0, 0.75, 0.3f, CompEngine::kLightVelocity}});
            break;
        }
        break;
    case CompPattern::Bossa:
        addHits(hits, {{0.0, 0.75, 0.0f, CompEngine::kCoreVelocity},
                       {1.5, 0.75, 0.0f, CompEngine::kCoreVelocity},
                       {2.5, 0.5, 0.5f, CompEngine::kLightVelocity},
                       {3.5, 0.5, 0.3f, CompEngine::kLightVelocity}});
        break;
    case CompPattern::PopEighths:
        for (int step = 0; step < kEighthsPerBar; ++step)
            hits.push_back({step * kEighth, 0.45, step % 2 == 0 ? 0.0f : 0.3f,
                            step % 2 == 0 ? CompEngine::kCoreVelocity : CompEngine::kLightVelocity});
        break;
    case CompPattern::Stabs:
        addHits(hits, {{0.0, 0.25, 0.0f, CompEngine::kStabVelocity},
                       {1.75, 0.25, 0.6f, CompEngine::kStabVelocity},
                       {2.5, 0.25, 0.2f, CompEngine::kStabVelocity}});
        break;
    case CompPattern::OffbeatSkank:
        for (const double beat : {0.5, 1.5, 2.5, 3.5})
            hits.push_back({beat, 0.25, 0.0f, CompEngine::kCoreVelocity});
        break;
    case CompPattern::Sustained:
    case CompPattern::ArpeggiatedPad:
    case CompPattern::FollowStyle:
        break;
    }
    return hits;
}

class BarBuilder
{
public:
    BarBuilder(const CompEngine& owner, const CompSettings& settings, const AnalyzedProgression& analyzed,
               std::int64_t bar, CompBar& notes) noexcept
        : engine(owner), source(analyzed), output(notes), density(settings.density),
          rolled(settings.rolled), rollSpreadMs(settings.rollSpreadMs), sectionAware(settings.sectionAware),
          random(Random::mix(settings.seed, static_cast<std::uint64_t>(bar), kCompStream))
    {
        start = settings.meter.barStart(bar);
        end = settings.meter.barStart(bar + 1);
    }

    void build(CompPattern pattern) noexcept
    {
        if (sectionAware && density <= kThresholdEpsilon)
            return;
        if (pattern == CompPattern::Sustained || pattern == CompPattern::FollowStyle)
            sustained();
        else if (pattern == CompPattern::ArpeggiatedPad)
            arpeggiated();
        else
            for (const Hit& hit : hitsOf(pattern, random))
                strike(hit);
    }

private:
    ChordSpan spanAt(double ppq) const noexcept
    {
        return ProgressionTimeline::at(source.progression, ppq);
    }

    const Chord& chordOf(const ChordSpan& span) const noexcept
    {
        return source.progression.slots[static_cast<std::size_t>(span.index)].chord;
    }

    void sound(double onset, double length, const CompChord& chord, int velocity) noexcept
    {
        for (std::size_t voice = 0; voice < chord.size(); ++voice)
        {
            const float offset = rolled
                                     ? std::min(rollSpreadMs, rollSpreadMs * static_cast<float>(voice) /
                                                                   std::max<std::size_t>(1, chord.size() - 1))
                                     : 0.0f;
            output.push_back({onset, static_cast<float>(length),
                              static_cast<std::uint8_t>(std::clamp(chord[voice], 0, kHighestNote)),
                              static_cast<std::uint8_t>(velocity), static_cast<std::uint8_t>(voice), offset});
        }
    }

    void strike(const Hit& hit) noexcept
    {
        const double onset = start + hit.beat;
        if (onset >= end - kTimeEpsilon || density + kThresholdEpsilon < hit.threshold)
            return;
        const ChordSpan current = spanAt(onset);
        const ChordSpan next = spanAt(end);
        const bool chordChange = current.index >= 0 && next.index >= 0 &&
                                 pitchClassOf(chordOf(next).bass) != pitchClassOf(chordOf(current).bass);
        const bool anticipates = sectionAware
                                     ? density >= 0.5f - kThresholdEpsilon && chordChange &&
                                           onset + kEighth >= end - kTimeEpsilon
                                     : onset + kEighth >= end - kTimeEpsilon;
        const ChordSpan span = spanAt(anticipates ? end : onset);
        const double limit = anticipates ? end : std::min(span.end, end);
        sound(onset, std::min(hit.length, limit - onset), engine.voicingOf(span.index), hit.velocity);
    }

    void sustained() noexcept
    {
        double onset = start;
        while (onset < end - kTimeEpsilon)
        {
            const ChordSpan span = spanAt(onset);
            const double finish = std::min(span.end, end);
            sound(onset, finish - onset, engine.voicingOf(span.index), CompEngine::kCoreVelocity);
            onset = finish;
        }
    }

    void arpeggiated() noexcept
    {
        for (int step = 0; start + step * kEighth < end - kTimeEpsilon; ++step)
        {
            const double onset = start + step * kEighth;
            const ChordSpan span = spanAt(onset);
            const CompChord& chord = engine.voicingOf(span.index);
            if (chord.size() == 0)
                continue;
            const auto voice = static_cast<std::size_t>(step) % chord.size();
            const double finish = std::min(span.end, end);
            output.push_back({onset, static_cast<float>(finish - onset),
                              static_cast<std::uint8_t>(std::clamp(chord[voice], 0, kHighestNote)),
                              static_cast<std::uint8_t>(CompEngine::kLightVelocity), static_cast<std::uint8_t>(voice)});
        }
    }

    const CompEngine& engine;
    const AnalyzedProgression& source;
    CompBar& output;
    float density;
    bool rolled;
    float rollSpreadMs;
    bool sectionAware;
    Random random;
    double start = 0.0;
    double end = 0.0;
};
}

CompPattern CompEngine::resolve(CompPattern pattern, ImprovStyle followed) noexcept
{
    if (pattern != CompPattern::FollowStyle)
        return pattern;
    switch (followed)
    {
    case ImprovStyle::Bebop:
    case ImprovStyle::Blues:
    case ImprovStyle::Modal:
        return CompPattern::SwingComp;
    case ImprovStyle::LoFi:
        return CompPattern::Charleston;
    case ImprovStyle::Latin:
        return CompPattern::Bossa;
    case ImprovStyle::Funk:
        return CompPattern::Stabs;
    case ImprovStyle::Pop:
    case ImprovStyle::Rock:
        return CompPattern::PopEighths;
    case ImprovStyle::Ambient:
    case ImprovStyle::Classical:
        return CompPattern::ArpeggiatedPad;
    case ImprovStyle::Ballad:
    case ImprovStyle::Cinematic:
        break;
    }
    return CompPattern::Sustained;
}

void CompEngine::normalizeRange(int& low, int& high) noexcept
{
    low = std::clamp(low, 0, kHighestNote - kMinimumSpan);
    high = std::clamp(high, low + kMinimumSpan, kHighestNote);
}

CompChord CompEngine::structure(const Chord& chord, CompVoicing type) noexcept
{
    const ChordIntervals intervals = intervalsOf(chord);
    CompChord shape;
    switch (type)
    {
    case CompVoicing::Shell:
        shape = makeChord({0, intervals.third, intervals.seventh == kOctave ? intervals.fifth : intervals.seventh});
        break;
    case CompVoicing::RootlessA:
        shape = makeChord({intervals.third, intervals.fifth, intervals.seventh, intervals.ninth + kOctave});
        break;
    case CompVoicing::RootlessB:
        shape = makeChord(
            {intervals.seventh, intervals.ninth + kOctave, intervals.third + kOctave, intervals.fifth + kOctave});
        break;
    case CompVoicing::Close:
        shape = closeShape(chord);
        break;
    case CompVoicing::Drop2:
        shape = dropSecond(closeShape(chord));
        break;
    case CompVoicing::Quartal:
        shape = quartalShape(chord);
        break;
    case CompVoicing::Triad:
        shape = makeChord({0, intervals.third, intervals.fifth});
        break;
    }
    sortAscending(shape);
    return shape;
}

CompChord CompEngine::place(const Chord& chord, CompVoicing type, int low, int high) noexcept
{
    normalizeRange(low, high);
    const CompChord shape = structure(chord, type);
    const double centre = 0.5 * static_cast<double>(low + high);
    CompChord best;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (int shift = kLowestShift; shift <= kHighestShift; ++shift)
    {
        const CompChord candidate = transposed(shape, chord.root, shift);
        if (candidate.size() == 0 || !fits(candidate, low, high))
            continue;
        double mean = 0.0;
        for (const int pitch : candidate)
            mean += static_cast<double>(pitch);
        mean /= static_cast<double>(candidate.size());
        const double distance = std::abs(mean - centre);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = candidate;
        }
    }
    if (best.size() == 0)
        return folded(transposed(shape, chord.root, 0), low, high);
    return best;
}

CompChord CompEngine::lead(const CompChord& previous, const Chord& from, const Chord& to, CompVoicing type, int low,
                           int high) noexcept
{
    normalizeRange(low, high);
    if (previous.size() == 0)
        return place(to, type, low, high);
    CompChord best;
    float bestCost = kUnplaceable;
    for (const CompChord& shape : shapesOf(to, type))
        for (int shift = kLowestShift; shift <= kHighestShift; ++shift)
        {
            const CompChord candidate = transposed(shape, to.root, shift);
            if (!fits(candidate, low, high))
                continue;
            const float cost = transitionCost(previous, from, to, candidate, low, high);
            if (cost < bestCost)
            {
                bestCost = cost;
                best = candidate;
            }
        }
    if (best.size() == 0)
        return place(to, type, low, high);
    return best;
}

void CompEngine::prepare(const CompSettings& settings, const AnalyzedProgression& source) noexcept
{
    int low = settings.low;
    int high = settings.high;
    normalizeRange(low, high);
    const std::size_t slots = source.progression.slots.size();
    if (preparedSource == &source && preparedRevision == source.progression.revision && preparedSlots == slots &&
        preparedVoicing == settings.voicing && preparedLow == low && preparedHigh == high)
        return;

    preparedSource = &source;
    preparedRevision = source.progression.revision;
    preparedSlots = slots;
    preparedVoicing = settings.voicing;
    preparedLow = low;
    preparedHigh = high;
    for (std::size_t index = 0; index < slots; ++index)
    {
        const Chord& chord = source.progression.slots[index].chord;
        chain[index] = index == 0 ? place(chord, settings.voicing, low, high)
                                  : lead(chain[index - 1], source.progression.slots[index - 1].chord, chord,
                                         settings.voicing, low, high);
    }
}

const CompChord& CompEngine::voicingOf(int slot) const noexcept
{
    return chain[static_cast<std::size_t>(std::clamp(slot, 0, kMaxChords - 1))];
}

void CompEngine::planBar(const CompSettings& settings, const AnalyzedProgression& source, std::int64_t bar,
                         CompBar& output) const noexcept
{
    if (source.progression.slots.size() == 0)
        return;
    BarBuilder builder{*this, settings, source, bar, output};
    builder.build(resolve(settings.pattern, settings.followed));
}
}
