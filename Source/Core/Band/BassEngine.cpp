#include "Core/Band/BassEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "Core/Constants.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Random.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/ChordQuality.h"

namespace arpe
{
namespace
{
constexpr std::uint64_t kBassStream = 0x42415353;
constexpr int kHighestNote = 127;
constexpr int kHomeDivisor = 3;
constexpr int kPerfectFifth = 7;
constexpr int kMinorSeventh = 10;
constexpr int kOctave = 12;
constexpr int kSemitone = 1;
constexpr int kWalkingReach = 5;
constexpr int kChordToneWeight = 3;
constexpr int kScaleToneWeight = 1;
constexpr int kStrongBeatIndex = 2;
constexpr std::array<int, 3> kFifthIntervals{7, 6, 8};
constexpr double kTimeEpsilon = 1.0e-6;
constexpr double kBeat = 1.0;
constexpr double kEighth = 0.5;
constexpr double kSixteenth = 0.25;
constexpr double kHalfBar = 2.0;
constexpr double kBossaFifthBeat = 1.5;
constexpr double kBossaRootBeats = 1.5;
constexpr double kBossaFifthBeats = 2.0;
constexpr double kTumbaoFirstBeat = 1.5;
constexpr double kTumbaoFirstTarget = 2.0;
constexpr double kTumbaoSecondBeat = 3.0;
constexpr double kTumbaoSecondBeats = 2.5;
constexpr double kTwoFeelApproachRoom = 4.0;

enum class Tone : std::uint8_t
{
    Root,
    Octave,
    Seventh,
    Ghost
};

struct Hit
{
    double beat;
    double length;
    Tone tone;
    int velocity;
};

constexpr std::array<Hit, 9> kFunkHits{{
    {0.0, kEighth, Tone::Root, BassEngine::kAccentVelocity},
    {0.75, kSixteenth, Tone::Ghost, BassEngine::kGhostVelocity},
    {1.25, kSixteenth, Tone::Octave, BassEngine::kBeatVelocity},
    {1.5, kEighth, Tone::Root, BassEngine::kBeatVelocity},
    {2.5, kSixteenth, Tone::Ghost, BassEngine::kGhostVelocity},
    {2.75, kSixteenth, Tone::Seventh, BassEngine::kBeatVelocity},
    {3.0, kEighth, Tone::Octave, BassEngine::kAccentVelocity},
    {3.5, kSixteenth, Tone::Ghost, BassEngine::kGhostVelocity},
    {3.75, kSixteenth, Tone::Seventh, BassEngine::kBeatVelocity},
}};

int pitchClassOf(int value) noexcept
{
    return ((value % kPitchClasses) + kPitchClasses) % kPitchClasses;
}

int fifthIntervalOf(const Chord& chord) noexcept
{
    const ChordQualityDefinition& definition = definitionOf(chord.quality);
    for (const int interval : kFifthIntervals)
        for (std::size_t index = 0; index < definition.toneCount; ++index)
            if (definition.tones[index] == interval)
                return interval;
    return kPerfectFifth;
}

class BarBuilder
{
public:
    BarBuilder(const BassSettings& settings, const AnalyzedProgression& analyzed, std::int64_t bar,
               BassBar& notes) noexcept
        : source(analyzed), output(notes),
          random(Random::mix(settings.seed, static_cast<std::uint64_t>(bar), kBassStream)), low(settings.low),
          high(settings.high), sectionAware(settings.sectionAware)
    {
        BassEngine::normalizeRange(low, high);
        home = low + (high - low) / kHomeDivisor;
        start = settings.meter.barStart(bar);
        end = settings.meter.barStart(bar + 1);
    }

    void build(BassStyle style) noexcept
    {
        switch (style)
        {
        case BassStyle::Walking:
            walking();
            break;
        case BassStyle::TwoFeel:
            twoFeel();
            break;
        case BassStyle::RootEighths:
            rootEighths();
            break;
        case BassStyle::Bossa:
            bossa();
            break;
        case BassStyle::Tumbao:
            tumbao();
            break;
        case BassStyle::Funk:
            funk();
            break;
        case BassStyle::Pedal:
        case BassStyle::FollowStyle:
            pedal();
            break;
        }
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

    bool startsChord(double ppq) const noexcept
    {
        return std::abs(spanAt(ppq).start - ppq) < kTimeEpsilon;
    }

    bool changesAt(double ppq) const noexcept
    {
        if (!startsChord(ppq))
            return false;
        const double before = std::nextafter(ppq, -std::numeric_limits<double>::infinity());
        return !(chordOf(spanAt(ppq)) == chordOf(spanAt(before)));
    }

    int place(int pitchClass, int reference) const noexcept
    {
        int best = -1;
        for (int pitch = low; pitch <= high; ++pitch)
            if (pitchClassOf(pitch) == pitchClass &&
                (best < 0 || std::abs(pitch - reference) < std::abs(best - reference)))
                best = pitch;
        return best;
    }

    int rootAt(double ppq) const noexcept
    {
        return place(chordOf(spanAt(ppq)).bass, home);
    }

    int fifthAt(double ppq) const noexcept
    {
        const Chord& chord = chordOf(spanAt(ppq));
        return place(pitchClassOf(chord.root + fifthIntervalOf(chord)), rootAt(ppq));
    }

    int above(int pitch, int interval) const noexcept
    {
        if (pitch + interval <= high)
            return pitch + interval;
        if (pitch + interval - kOctave >= low)
            return pitch + interval - kOctave;
        return pitch;
    }

    int toneAt(Tone tone, double ppq) const noexcept
    {
        const int root = rootAt(ppq);
        switch (tone)
        {
        case Tone::Octave:
            return above(root, kOctave);
        case Tone::Seventh:
            return above(root, kMinorSeventh);
        case Tone::Root:
        case Tone::Ghost:
            break;
        }
        return root;
    }

    int approachTo(double target, int previous) noexcept
    {
        const int next = rootAt(target);
        const std::array<int, 4> options{next - kSemitone, next + kSemitone, next + kPerfectFifth,
                                         next - kPerfectFifth};
        std::array<int, 4> valid{};
        int count = 0;
        for (const int option : options)
            if (option >= low && option <= high && option != previous)
                valid[static_cast<std::size_t>(count++)] = option;
        if (count == 0)
            return next;
        return valid[static_cast<std::size_t>(random.nextInt(count))];
    }

    void add(double beat, double length, int pitch, int velocity, bool crossesBar = false) noexcept
    {
        const double onset = start + beat;
        if (onset >= end - kTimeEpsilon || pitch < 0)
            return;
        double limit = crossesBar ? length : std::min(length, end - onset);
        if (sectionAware)
        {
            const ChordSpan first = spanAt(onset);
            if (first.index >= 0)
            {
                const Chord& firstChord = chordOf(first);
                for (double position = std::max(onset + kTimeEpsilon, first.end);
                     position < onset + limit - kTimeEpsilon;)
                {
                    const ChordSpan next = spanAt(position);
                    if (next.index < 0)
                        break;
                    const Chord& nextChord = chordOf(next);
                    if (pitchClassOf(firstChord.bass) != pitchClassOf(nextChord.bass))
                    {
                        limit = std::min(limit, next.start - onset);
                        break;
                    }
                    if (next.end <= position + kTimeEpsilon)
                        break;
                    position = next.end;
                }
            }
        }
        if (limit < kTimeEpsilon)
            return;
        output.push_back({onset, static_cast<float>(limit),
                          static_cast<std::uint8_t>(std::clamp(pitch, 0, kHighestNote)),
                          static_cast<std::uint8_t>(velocity)});
    }

    int walkingStep(double ppq, int previous, bool strong) noexcept
    {
        const Chord& chord = chordOf(spanAt(ppq));
        const std::uint16_t tones = pitchClassMask(chord);
        const std::uint16_t scale = static_cast<std::uint16_t>(scaleMask(chord) & ~avoidMask(chord));
        std::array<int, 2 * kWalkingReach + 1> candidates{};
        std::array<int, 2 * kWalkingReach + 1> weights{};
        int count = 0;
        int total = 0;
        for (int pitch = std::max(low, previous - kWalkingReach); pitch <= std::min(high, previous + kWalkingReach);
             ++pitch)
        {
            if (pitch == previous)
                continue;
            const auto bit = static_cast<std::uint16_t>(1u << pitchClassOf(pitch));
            const bool chordTone = (tones & bit) != 0;
            const bool scaleTone = (scale & bit) != 0;
            if (!chordTone && (strong || !scaleTone))
                continue;
            candidates[static_cast<std::size_t>(count)] = pitch;
            weights[static_cast<std::size_t>(count)] = chordTone ? kChordToneWeight : kScaleToneWeight;
            total += weights[static_cast<std::size_t>(count)];
            ++count;
        }
        if (count == 0)
            return fifthAt(ppq);
        int pick = random.nextInt(total);
        for (int index = 0; index < count; ++index)
        {
            pick -= weights[static_cast<std::size_t>(index)];
            if (pick < 0)
                return candidates[static_cast<std::size_t>(index)];
        }
        return candidates[static_cast<std::size_t>(count - 1)];
    }

    void walking() noexcept
    {
        int previous = rootAt(start);
        for (int beat = 0; start + beat < end - kTimeEpsilon; ++beat)
        {
            const double ppq = start + beat;
            const ChordSpan span = spanAt(ppq);
            int pitch = 0;
            if (beat == 0 || startsChord(ppq))
                pitch = rootAt(ppq);
            else if (ppq + kBeat >= span.end - kTimeEpsilon)
                pitch = approachTo(span.end, previous);
            else
                pitch = walkingStep(ppq, previous, beat == kStrongBeatIndex);
            add(beat, kBeat, pitch, beat == 0 ? BassEngine::kAccentVelocity : BassEngine::kBeatVelocity);
            previous = pitch;
        }
    }

    void twoFeel() noexcept
    {
        const double length = end - start;
        const bool changeAhead = changesAt(end) && length >= kTwoFeelApproachRoom - kTimeEpsilon;
        add(0.0, kHalfBar, rootAt(start), BassEngine::kAccentVelocity);
        const double half = start + kHalfBar;
        const int second = startsChord(half) ? rootAt(half) : fifthAt(half);
        add(kHalfBar, changeAhead ? kBeat : kHalfBar, second, BassEngine::kBeatVelocity);
        if (changeAhead)
            add(kHalfBar + kBeat, kBeat, approachTo(end, second), BassEngine::kBeatVelocity);
    }

    void rootEighths() noexcept
    {
        int previous = rootAt(start);
        for (int step = 0; start + step * kEighth < end - kTimeEpsilon; ++step)
        {
            const double beat = step * kEighth;
            const double ppq = start + beat;
            const double chordEnd = spanAt(ppq).end;
            const bool beforeChange = ppq + kEighth >= chordEnd - kTimeEpsilon && changesAt(chordEnd);
            const int pitch = beforeChange && sectionAware
                                  ? approachTo(chordEnd, previous)
                                  : beforeChange ? toneAt(Tone::Octave, ppq) : rootAt(ppq);
            const bool onBeat = step % 2 == 0;
            add(beat, kEighth, pitch, onBeat ? BassEngine::kAccentVelocity : BassEngine::kBeatVelocity);
            previous = pitch;
        }
    }

    void bossa() noexcept
    {
        add(0.0, kBossaRootBeats, rootAt(start), BassEngine::kAccentVelocity);
        add(kBossaFifthBeat, kBossaFifthBeats, fifthAt(start + kBossaFifthBeat), BassEngine::kBeatVelocity);
        const double anticipation = end - start - kEighth;
        if (anticipation >= kBossaFifthBeat + kBossaFifthBeats - kTimeEpsilon)
            add(anticipation, kEighth, rootAt(end), BassEngine::kBeatVelocity);
    }

    void tumbao() noexcept
    {
        add(kTumbaoFirstBeat, kTumbaoSecondBeat - kTumbaoFirstBeat, rootAt(start + kTumbaoFirstTarget),
            BassEngine::kAccentVelocity);
        add(kTumbaoSecondBeat, kTumbaoSecondBeats, rootAt(end), BassEngine::kAccentVelocity, true);
    }

    void funk() noexcept
    {
        int previous = rootAt(start);
        for (const Hit& hit : kFunkHits)
        {
            const double ppq = start + hit.beat;
            const double chordEnd = spanAt(ppq).end;
            const bool beforeChange = ppq + hit.length >= chordEnd - kTimeEpsilon && changesAt(chordEnd);
            const int pitch = beforeChange && sectionAware ? approachTo(chordEnd, previous) : toneAt(hit.tone, ppq);
            add(hit.beat, hit.length, pitch, hit.velocity);
            previous = pitch;
        }
    }

    void pedal() noexcept
    {
        const ChordSpan span = spanAt(start);
        const Key& key = source.analysis.keys[static_cast<std::size_t>(span.index)];
        add(0.0, end - start, place(key.root, home), BassEngine::kBeatVelocity);
    }

    const AnalyzedProgression& source;
    BassBar& output;
    Random random;
    int low = 0;
    int high = 0;
    int home = 0;
    double start = 0.0;
    double end = 0.0;
    bool sectionAware = false;
};
}

BassStyle BassEngine::resolve(BassStyle style, ImprovStyle followed) noexcept
{
    if (style != BassStyle::FollowStyle)
        return style;
    switch (followed)
    {
    case ImprovStyle::Bebop:
    case ImprovStyle::Blues:
    case ImprovStyle::Modal:
        return BassStyle::Walking;
    case ImprovStyle::Ballad:
    case ImprovStyle::Classical:
    case ImprovStyle::LoFi:
        return BassStyle::TwoFeel;
    case ImprovStyle::Latin:
        return BassStyle::Bossa;
    case ImprovStyle::Funk:
        return BassStyle::Funk;
    case ImprovStyle::Pop:
    case ImprovStyle::Rock:
        return BassStyle::RootEighths;
    case ImprovStyle::Ambient:
    case ImprovStyle::Cinematic:
        break;
    }
    return BassStyle::Pedal;
}

void BassEngine::normalizeRange(int& low, int& high) noexcept
{
    low = std::clamp(low, 0, kHighestNote - kMinimumSpan + 1);
    high = std::clamp(high, low + kMinimumSpan - 1, kHighestNote);
}

void BassEngine::planBar(const BassSettings& settings, const AnalyzedProgression& source, std::int64_t bar,
                         BassBar& output) noexcept
{
    if (source.progression.slots.size() == 0)
        return;
    BarBuilder builder{settings, source, bar, output};
    builder.build(resolve(settings.style, settings.followed));
}
}
