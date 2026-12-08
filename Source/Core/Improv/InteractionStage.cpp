#include "Core/Improv/InteractionStage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "Core/Improv/ExpressionShaper.h"
#include "Core/Improv/MotifEngine.h"
#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Random.h"
#include "Core/Song/SongPlan.h"
#include "Core/Theory/ChordScaleSelector.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr double kEpsilon = 1.0e-6;
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr int kTicksPerBeatForKey = 12;
constexpr int kHighestNote = 127;
constexpr int kOctave = 12;
constexpr int kEnsembleRegisterGapSemitones = 7;
constexpr int kColourChangePenalty = 1000;
constexpr std::uint16_t kChromaticMask = 0xFFF;
constexpr std::uint64_t kTimingStream = 0x54494d;
constexpr std::uint64_t kListenStream = 0x4c5354;
constexpr std::uint64_t kAnswerStream = 0x414e53;
constexpr int kMinimumTradeBars = 2;
constexpr int kMaximumTradeBars = 8;
constexpr int kAnswerOperations = 3;
constexpr int kSequenceUp = 1;
constexpr int kSequenceDown = 2;
constexpr int kVariedEnding = 3;
constexpr std::array<int, 2> kThirdBelow{3, 4};
constexpr std::array<int, 2> kSixthBelow{8, 9};
constexpr std::array<int, 5> kListenShifts{0, kOctave, -kOctave, 2 * kOctave, -2 * kOctave};

struct LocalHarmony
{
    Chord chord{};
    ChordScale scale{};
    PitchClassClasses classes{};
};

LocalHarmony harmonyAt(const AnalyzedProgression& source, double ppq) noexcept
{
    LocalHarmony local;
    const ChordSpan span = ProgressionTimeline::at(source.progression, ppq);
    if (span.index < 0)
    {
        local.scale.mask = kChromaticMask;
        local.classes.fill(NoteClass::Passing);
        return local;
    }
    const auto index = static_cast<std::size_t>(span.index);
    local.chord = source.progression.slots[index].chord;
    const ChordFunction& function = source.analysis.functions[index];
    const Chord* target = function.resolvesTo >= 0
                              ? &source.progression.slots[static_cast<std::size_t>(function.resolvesTo)].chord
                              : nullptr;
    local.scale = ChordScaleSelector::select(source.progression.slots[index], function, source.analysis.keys[index],
                                              target, source.analysis.keyConfidence[index]);
    if (local.scale.mask == 0)
        local.scale.mask = kChromaticMask;
    local.classes = ChordScaleSelector::classify(local.chord, local.scale);
    return local;
}

bool inMask(std::uint16_t mask, int pitch) noexcept
{
    return (mask >> pitchClassOf(pitch) & 1u) != 0;
}

bool isChordTone(const PitchClassClasses& classes, int pitch) noexcept
{
    const NoteClass noteClass = ChordScaleSelector::classOf(classes, pitch);
    return noteClass == NoteClass::ChordTone || noteClass == NoteClass::GuideTone;
}

double soundingEndAt(const SoundingNote& note, double horizon, double chordEnd) noexcept
{
    const double end = note.ppq + note.length;
    const bool heldAtHorizon = note.source == PartId::Voices && end > horizon + kEpsilon;
    return heldAtHorizon ? chordEnd : end;
}

struct BandPressure
{
    std::array<bool, kHighestNote + 1> blocked{};
    std::array<std::uint8_t, kHighestNote + 1> blocker{};

    void block(int pitch, PartId source) noexcept
    {
        if (pitch < 0 || pitch > kHighestNote)
            return;
        const auto slot = static_cast<std::size_t>(pitch);
        blocked[slot] = true;
        blocker[slot] = static_cast<std::uint8_t>(indexOf(source));
    }
};

BandPressure pressureOfBand(double ppq, double length, double horizon, double chordEnd, const SoundingNote* notes,
                            std::size_t count) noexcept
{
    BandPressure pressure;
    for (std::size_t index = 0; index < count; ++index)
    {
        const SoundingNote& other = notes[index];
        const double end = soundingEndAt(other, horizon, chordEnd);
        if (other.source == PartId::Drums || other.ppq > horizon + kEpsilon || ppq >= end)
            continue;
        for (int distance = 1; distance < kEnsembleRegisterGapSemitones; ++distance)
        {
            pressure.block(other.pitch - distance, other.source);
            pressure.block(other.pitch + distance, other.source);
        }
        if (std::min(ppq + length, end) - ppq > ClashChecker::kMinimumOverlapBeats)
        {
            pressure.block(other.pitch - ClashChecker::kFlatNinthSpan, other.source);
            pressure.block(other.pitch + ClashChecker::kFlatNinthSpan, other.source);
        }
    }
    return pressure;
}

int coordinateEnsemblePitch(const PhraseRequest& request, const PlannedNote& note, double horizon, int pitch,
                            std::array<int, kPartCount>& rejections) noexcept
{
    if (request.settings.safety == ImprovSafety::Free || request.source == nullptr ||
        request.soundingNotes == nullptr || request.soundingCount == 0 || note.length <= 0.0f || pitch < 0 ||
        pitch > kHighestNote)
        return pitch;
    const ChordSpan span = ProgressionTimeline::at(request.source->progression, horizon);
    if (span.index < 0)
        return pitch;
    const auto pressure = pressureOfBand(note.ppq, static_cast<double>(note.length), horizon, span.end,
                                         request.soundingNotes, request.soundingCount);
    if (!pressure.blocked[static_cast<std::size_t>(pitch)])
        return pitch;
    ++rejections[pressure.blocker[static_cast<std::size_t>(pitch)]];

    SafetyContext safety;
    safety.source = request.source;
    safety.songPlan = request.songPlan;
    safety.style = request.style.style;
    safety.safety = ImprovSafety::Strict;
    safety.low = request.settings.low;
    safety.high = request.settings.high;
    safety.meter = request.songPlan != nullptr ? request.songPlan->meter : request.settings.meter;
    const SlotMasks masks = safety.masksAt(note.ppq);
    const bool intentional = inMask(static_cast<std::uint16_t>(masks.chordTones | masks.intentionalTensions), pitch);

    int best = -1;
    int bestRank = 0;
    const int low = std::clamp(request.settings.low, 0, kHighestNote);
    const int high = std::clamp(request.settings.high, low, kHighestNote);
    for (int candidate = low; candidate <= high; ++candidate)
    {
        if (pressure.blocked[static_cast<std::size_t>(candidate)] || !inMask(masks.allowed, candidate))
            continue;
        const bool changesColour = intentional && pitchClassOf(candidate) != pitchClassOf(pitch);
        const int rank = std::abs(candidate - pitch) * 10 + (inMask(masks.chordTones, candidate) ? 0 : 1) +
                         (changesColour ? kColourChangePenalty : 0);
        if (best >= 0 && rank >= bestRank)
            continue;
        PlannedNote repaired = note;
        repaired.note = static_cast<std::uint8_t>(candidate);
        if (NoteSafetyGuard::classify(safety, &repaired, 1, 0) != WrongNote::None)
            continue;
        best = candidate;
        bestRank = rank;
    }
    if (best >= 0)
        return best;
    return inMask(masks.chordTones, pitch) ? pitch : -1;
}

int floorTone(int pitch, std::uint16_t mask) noexcept
{
    int tone = pitch;
    while (tone > 0 && !inMask(mask, tone))
        --tone;
    return tone;
}

int scaleSteps(int from, int to, std::uint16_t mask, int& alteration) noexcept
{
    const int base = floorTone(from, mask);
    const int target = floorTone(to, mask);
    alteration = to - target;
    int steps = 0;
    if (target > base)
    {
        for (int pitch = base + 1; pitch <= target; ++pitch)
            steps += inMask(mask, pitch) ? 1 : 0;
    }
    else
    {
        for (int pitch = target; pitch < base; ++pitch)
            steps -= inMask(mask, pitch) ? 1 : 0;
    }
    return steps;
}

int foldIntoRange(int pitch, int low, int high) noexcept
{
    int folded = pitch;
    while (folded > high)
        folded -= kOctave;
    while (folded < low)
        folded += kOctave;
    return std::clamp(folded, low, high);
}

double quantise(double beats) noexcept
{
    return std::round(beats / InteractionStage::kQuantumBeats) * InteractionStage::kQuantumBeats;
}

double articulationFactor(ArticulationMode mode) noexcept
{
    switch (mode)
    {
    case ArticulationMode::Staccato:
        return ExpressionShaper::kStaccatoFactor;
    case ArticulationMode::Normal:
        return ExpressionShaper::kNormalFactor;
    case ArticulationMode::Legato:
        break;
    }
    return 1.0;
}

std::int64_t floorDivide(std::int64_t value, std::int64_t divisor) noexcept
{
    std::int64_t quotient = value / divisor;
    if (value % divisor != 0 && (value < 0) != (divisor < 0))
        --quotient;
    return quotient;
}

bool sourceReady(const PhraseRequest& request) noexcept
{
    return request.source != nullptr && request.source->progression.slots.size() > 0;
}
}

std::int64_t InteractionStage::sampleAt(const StageTiming& timing, double ppq) noexcept
{
    return timing.anchorSample + static_cast<std::int64_t>(std::llround((ppq - timing.anchorPpq) * timing.samplesPerQuarter));
}

double InteractionStage::ppqAt(const StageTiming& timing, std::int64_t sample) noexcept
{
    return timing.anchorPpq + static_cast<double>(sample - timing.anchorSample) / timing.samplesPerQuarter;
}

int InteractionStage::harmonyPitch(const AnalyzedProgression& source, double ppq, int lead, HarmonyInterval interval,
                                   const std::array<bool, kMidiNoteCount>& taken, ImprovSafety safety,
                                   ImprovStyle style) noexcept
{
    const LocalHarmony local = harmonyAt(source, ppq);
    const auto& primary = interval == HarmonyInterval::Third ? kThirdBelow : kSixthBelow;
    const auto& secondary = interval == HarmonyInterval::Third ? kSixthBelow : kThirdBelow;
    const auto free = [&](int pitch) { return pitch >= 0 && pitch < kMidiNoteCount && !taken[static_cast<std::size_t>(pitch)]; };

    const ChordSpan span = ProgressionTimeline::at(source.progression, ppq);
    if (safety != ImprovSafety::Free && span.index >= 0)
    {
        const SlotMasks masks = NoteSafetyGuard::masksOf(source, static_cast<std::size_t>(span.index), style);
        int best = -1;
        int bestRank = 0;
        for (int distance = primary[0] - NoteSafetyGuard::kMaximumRepairDistance;
             distance <= primary[1] + NoteSafetyGuard::kMaximumRepairDistance; ++distance)
        {
            const int pitch = lead - distance;
            if (!free(pitch) || !inMask(masks.allowed, pitch))
                continue;
            const int nominal = std::clamp(distance, primary[0], primary[1]);
            const int rank = (inMask(masks.chordTones, pitch) ? 0 : 100) + std::abs(distance - nominal);
            if (best < 0 || rank < bestRank)
            {
                best = pitch;
                bestRank = rank;
            }
        }
        return best;
    }

    for (const auto* group : {&primary, &secondary})
        for (const int distance : *group)
            if (free(lead - distance) && isChordTone(local.classes, lead - distance))
                return lead - distance;
    for (const int distance : primary)
        if (free(lead - distance) && inMask(local.scale.mask, lead - distance))
            return lead - distance;
    for (const int distance : primary)
        if (free(lead - distance))
            return lead - distance;
    return -1;
}

void InteractionStage::reset() noexcept
{
    leads.reset();
    for (ReactivePhrase& phrase : phrases)
        phrase = ReactivePhrase{};
    phraseCount = 0;
    phraseOldest = 0;
    lastCallEnd = -1;
    lastTradeBlock = std::numeric_limits<std::int64_t>::min();
    pending.clear();
    harmonyOf.fill(-1);
    harmonySounding.fill(false);
    rejections.fill(0);
}

void InteractionStage::clearPhrases() noexcept
{
    for (ReactivePhrase& phrase : phrases)
        phrase.notes.clear();
    phraseCount = 0;
    phraseOldest = 0;
    pending.clear();
}

void InteractionStage::receive(const PhraseRequest& request, const StageTiming& timing, const LeadEvent* events,
                               int eventCount, std::int64_t blockStart, std::int64_t blockEnd,
                               StageEvents& output) noexcept
{
    const bool harmony = request.settings.interaction == InteractionMode::Harmony && sourceReady(request);
    for (int index = 0; index < eventCount; ++index)
    {
        const LeadEvent& event = events[index];
        const std::int64_t sample = std::clamp(event.sample, blockStart, blockEnd - 1);
        const double ppq = ppqAt(timing, sample);
        const auto lead = static_cast<std::size_t>(event.note % kMidiNoteCount);
        const int sounding = harmonyOf[lead];
        if (sounding >= 0)
        {
            output.push_back({sample, ExpressionEventKind::NoteOff, static_cast<std::uint8_t>(sounding), 0, kRankNoteOff});
            harmonySounding[static_cast<std::size_t>(sounding)] = false;
            harmonyOf[lead] = -1;
        }

        if (!event.on)
        {
            leads.noteOff(sample, ppq, event.note);
            continue;
        }

        leads.noteOn(sample, ppq, event.note, event.velocity);
        if (!harmony)
            continue;
        const int pitch = harmonyPitch(*request.source, ppq, event.note, request.settings.harmony, harmonySounding,
                                      request.settings.safety, request.style.style);
        if (pitch < 0)
            continue;
        output.push_back({sample, ExpressionEventKind::NoteOn, static_cast<std::uint8_t>(pitch),
                          std::max<int>(1, event.velocity), kRankNoteOn});
        harmonyOf[lead] = pitch;
        harmonySounding[static_cast<std::size_t>(pitch)] = true;
    }
}

void InteractionStage::releaseHarmony(std::int64_t sample, StageEvents& output) noexcept
{
    for (std::size_t lead = 0; lead < harmonyOf.size(); ++lead)
    {
        if (harmonyOf[lead] < 0)
            continue;
        output.push_back({sample, ExpressionEventKind::NoteOff, static_cast<std::uint8_t>(harmonyOf[lead]), 0, kRankNoteOff});
        harmonySounding[static_cast<std::size_t>(harmonyOf[lead])] = false;
        harmonyOf[lead] = -1;
    }
}

void InteractionStage::forgetPending(std::int64_t blockStart) noexcept
{
    FixedVector<PendingNote, kMaxPendingNotes> kept;
    for (const PendingNote& note : pending)
        if (note.off >= blockStart)
            kept.push_back(note);
    pending = kept;
}

int InteractionStage::plannedPitch(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                                   std::int64_t on, std::int64_t off, std::int64_t blockStart,
                                   std::int64_t blockEnd) noexcept
{
    for (const PendingNote& decided : pending)
        if (std::abs(decided.ppq - note.ppq) < kEpsilon)
            return decided.pitch;
    if (on < blockStart)
        return note.note;
    if (on >= blockEnd || pending.size() == static_cast<std::size_t>(kMaxPendingNotes))
        return -1;

    const auto beat = static_cast<std::int64_t>(std::llround(timing.samplesPerQuarter * kSilenceBeats));
    const auto answerWait = static_cast<std::int64_t>(std::llround(timing.samplesPerQuarter * kAnswerWaitBeats));
    int pitch = note.note;
    switch (request.settings.interaction)
    {
    case InteractionMode::Listen:
        pitch = listenPitch(request, note, on, beat);
        break;
    case InteractionMode::CallAndResponse:
        pitch = leads.activeWithin(on, answerWait) || answering(on) ? -1 : note.note;
        break;
    case InteractionMode::Harmony:
        pitch = leads.activeWithin(on, beat) ? -1 : note.note;
        break;
    case InteractionMode::Off:
    case InteractionMode::Trade:
        break;
    }

    if (pitch >= 0)
        pitch = coordinateEnsemblePitch(request, note, std::min(note.ppq, ppqAt(timing, on)), pitch, rejections);
    pending.push_back({note.ppq, off, pitch});
    return pitch;
}

int InteractionStage::listenPitch(const PhraseRequest& request, const PlannedNote& note, std::int64_t on,
                                  std::int64_t beat) const noexcept
{
    const ImprovSettings& settings = request.settings;
    int pitch = note.note;
    if (leads.activeWithin(on, beat))
    {
        Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(std::llround(note.ppq * kTicksPerBeatForKey)),
                                  kListenStream)};
        if (static_cast<double>(random.nextFloat()) >= kListenDensity)
            return -1;
    }

    std::array<int, kMaxSoundingLeads> sounding{};
    const int soundingCount = leads.soundingPitches(on, sounding.data(), kMaxSoundingLeads);
    if (soundingCount == 0)
        return pitch;
    for (const int shift : kListenShifts)
    {
        const int candidate = note.note + shift;
        if (candidate < settings.low || candidate > settings.high)
            continue;
        bool clear = true;
        for (int index = 0; index < soundingCount && clear; ++index)
            clear = std::abs(candidate - sounding[static_cast<std::size_t>(index)]) >= kListenDistance;
        if (clear)
            return candidate;
    }
    return -1;
}

bool InteractionStage::answering(std::int64_t sample) const noexcept
{
    for (int order = 0; order < phraseCount; ++order)
    {
        const ReactivePhrase& phrase = phrases[static_cast<std::size_t>((phraseOldest + order) % kReactivePhrases)];
        if (phrase.callEnd < 0 || phrase.notes.size() == 0 || sample < phrase.start)
            continue;
        std::int64_t end = phrase.start;
        for (const ReactiveNote& note : phrase.notes)
            end = std::max(end, note.off);
        if (sample < end)
            return true;
    }
    return false;
}

void InteractionStage::answerCalls(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockEnd) noexcept
{
    const int count = leads.size();
    if (count == 0)
        return;

    const auto beat = static_cast<std::int64_t>(std::llround(timing.samplesPerQuarter * kSilenceBeats));
    int first = 0;
    bool open = false;
    std::int64_t lastOff = std::numeric_limits<std::int64_t>::min();
    for (int index = 0; index < count; ++index)
    {
        const LeadNote& note = leads.at(index);
        if (index > first && !open && note.onSample > lastOff + beat)
        {
            considerCall(request, timing, first, index - 1, lastOff, blockEnd);
            first = index;
            lastOff = std::numeric_limits<std::int64_t>::min();
        }
        if (note.held)
            open = true;
        else
            lastOff = std::max(lastOff, note.offSample);
    }
    if (!open)
        considerCall(request, timing, first, count - 1, lastOff, blockEnd);
}

void InteractionStage::considerCall(const PhraseRequest& request, const StageTiming& timing, int first, int last,
                                    std::int64_t callEnd, std::int64_t blockEnd) noexcept
{
    if (callEnd <= lastCallEnd)
        return;
    const double endPpq = ppqAt(timing, callEnd);
    const double answerPpq = std::ceil(endPpq + kSilenceBeats - kEpsilon);
    const std::int64_t answerStart = sampleAt(timing, answerPpq);
    if (answerStart >= blockEnd)
        return;

    lastCallEnd = callEnd;
    if (!sourceReady(request))
        return;

    const double capBeats = static_cast<double>(kAnswerCapBars) * request.settings.meter.beatsPerBar();
    Capture captured;
    const int firstPitch = capture(*request.source, first, last, leads.at(first).onPpq, capBeats, endPpq, captured);
    ReactivePhrase& phrase = openPhrase(answerStart, kNoLimit, callEnd, true);
    realise(request, timing, captured, firstPitch, answerPpq, static_cast<std::uint64_t>(callEnd), phrase);
}

int InteractionStage::capture(const AnalyzedProgression& source, int first, int last, double originPpq,
                              double capBeats, double cutoffPpq, Capture& output) const noexcept
{
    const int firstPitch = leads.at(first).note;
    for (int index = first; index <= last; ++index)
    {
        const LeadNote& note = leads.at(index);
        const double offset = quantise(note.onPpq - originPpq);
        if (offset < 0.0 || offset >= capBeats - kEpsilon)
            continue;
        if (output.size() > 0 && offset <= output[output.size() - 1].offset + kEpsilon)
            continue;

        CapturedNote captured;
        captured.offset = offset;
        const double offPpq = note.held ? cutoffPpq : std::min(note.offPpq, cutoffPpq);
        captured.length = std::min(std::max(kQuantumBeats, quantise(offPpq - note.onPpq)), capBeats - offset);
        int alteration = 0;
        const LocalHarmony local = harmonyAt(source, note.onPpq);
        captured.step = static_cast<std::int8_t>(scaleSteps(firstPitch, note.note, local.scale.mask, alteration));
        captured.alteration = static_cast<std::int8_t>(alteration);
        captured.velocity = note.velocity;
        captured.pitch = note.note;
        if (!output.push_back(captured))
            break;
    }
    return firstPitch;
}

std::int64_t InteractionStage::shiftSamples(const PhraseRequest& request, const StageTiming& timing, double ppq) const noexcept
{
    const ImprovSettings& settings = request.settings;
    Random random{Random::mix(settings.seed, static_cast<std::uint64_t>(std::llround(ppq * kTicksPerBeatForKey)),
                              kTimingStream)};
    const double human = ExpressionShaper::humanizeMilliseconds(static_cast<double>(settings.humanize), random.nextFloat());
    const double milliseconds = std::max(0.0, static_cast<double>(settings.feelMilliseconds) + human);
    return static_cast<std::int64_t>(std::llround(milliseconds * timing.sampleRate / kMillisecondsPerSecond));
}

void InteractionStage::realise(const PhraseRequest& request, const StageTiming& timing, const Capture& captured,
                               int firstPitch, double startPpq, std::uint64_t key, ReactivePhrase& phrase) noexcept
{
    if (captured.size() == 0)
        return;

    const ImprovSettings& settings = request.settings;
    const int low = std::clamp(settings.low, 0, kHighestNote);
    const int high = std::clamp(settings.high, low, kHighestNote);
    Random random{Random::mix(settings.seed, key, kAnswerStream)};
    const int operation = random.nextInt(kAnswerOperations) + kSequenceUp;
    const int shift = operation == kSequenceUp ? 1 : operation == kSequenceDown ? -1 : 0;

    const LocalHarmony opening = harmonyAt(*request.source, startPpq);
    const int target = foldIntoRange(firstPitch, low, high);
    const int nearest = MotifEngine::nearestInMask(target, pitchClassMask(opening.chord), low, high);
    const int anchor = nearest >= 0 ? nearest : target;
    const double factor = articulationFactor(settings.articulation);
    const int firstAlteration = captured[0].alteration;
    SafetyContext safety;
    const bool guarded = settings.safety != ImprovSafety::Free;
    if (guarded)
    {
        safety.source = request.source;
        safety.style = request.style.style;
        safety.safety = ImprovSafety::Strict;
        safety.low = low;
        safety.high = high;
        safety.meter = settings.meter;
    }

    for (std::size_t index = 0; index < captured.size(); ++index)
    {
        const CapturedNote& note = captured[index];
        const double ppq = startPpq + note.offset;
        const LocalHarmony local = harmonyAt(*request.source, ppq);
        int step = note.step + shift;
        if (operation == kVariedEnding && index + 1 == captured.size() && index > 0)
            --step;
        int pitch = MotifEngine::walkScale(anchor, step, local.scale.mask) + note.alteration - firstAlteration;

        const bool strong = settings.meter.metricWeight(ppq) >= Meter::kBeatWeight - kEpsilon;
        if (strong && !isChordTone(local.classes, pitch))
        {
            const int snapped = MotifEngine::nearestInMask(pitch, pitchClassMask(local.chord), low, high);
            pitch = snapped >= 0 ? snapped : pitch;
        }
        else if (ChordScaleSelector::classOf(local.classes, pitch) == NoteClass::Chromatic)
        {
            const int fitted = MotifEngine::nearestInMask(pitch, local.scale.mask, low, high);
            pitch = fitted >= 0 ? fitted : pitch;
        }
        pitch = foldIntoRange(pitch, low, high);

        double length = note.length * factor;
        if (index + 1 < captured.size())
            length = std::min(length, captured[index + 1].offset - note.offset);
        if (guarded)
        {
            PlannedNote planned;
            planned.ppq = ppq;
            planned.length = static_cast<float>(length);
            planned.note = static_cast<std::uint8_t>(pitch);
            NoteSafetyGuard::clipAtChange(safety, planned);
            if (NoteSafetyGuard::classify(safety, &planned, 1, 0) != WrongNote::None &&
                !NoteSafetyGuard::moveToAllowed(safety, planned))
                continue;
            pitch = planned.note;
            length = static_cast<double>(planned.length);
        }
        const std::int64_t offset = shiftSamples(request, timing, ppq);
        ReactiveNote reactive;
        reactive.on = sampleAt(timing, swingWarp(ppq, settings.swing)) + offset;
        reactive.off = std::max(sampleAt(timing, swingWarp(ppq + length, settings.swing)) + offset, reactive.on + 1);
        reactive.pitch = static_cast<std::uint8_t>(pitch);
        reactive.velocity = note.velocity;
        reactive.beats = static_cast<float>(length);
        phrase.notes.push_back(reactive);
    }

    if (phrase.notes.size() != captured.size())
        return;

    bool differsFromCall = false;
    for (std::size_t index = 0; index < captured.size(); ++index)
        differsFromCall = differsFromCall || phrase.notes[index].pitch != captured[index].pitch;
    if (differsFromCall)
        return;

    const std::size_t last = captured.size() - 1;
    const double ppq = startPpq + captured[last].offset;
    const LocalHarmony local = harmonyAt(*request.source, ppq);
    const bool strong = settings.meter.metricWeight(ppq) >= Meter::kBeatWeight - kEpsilon;
    const std::uint16_t alternateMask =
        guarded ? safety.masksAt(ppq).chordTones : strong ? pitchClassMask(local.chord) : local.scale.mask;
    const int original = phrase.notes[last].pitch;
    int alternative = -1;
    for (int distance = 1; distance <= high - low && alternative < 0; ++distance)
    {
        const int below = original - distance;
        const int above = original + distance;
        if (below >= low && inMask(alternateMask, below))
            alternative = below;
        else if (above <= high && inMask(alternateMask, above))
            alternative = above;
    }
    if (alternative < 0)
    {
        phrase.notes.clear();
        return;
    }
    phrase.notes[last].pitch = static_cast<std::uint8_t>(alternative);
}

int InteractionStage::dueTradeBlocks(const PhraseRequest& request, const StageTiming& timing, std::int64_t blockStart,
                                     std::int64_t blockEnd, TradeBlock* blocks, int capacity) noexcept
{
    const ImprovSettings& settings = request.settings;
    const auto length = static_cast<std::int64_t>(std::clamp(settings.tradeBars, kMinimumTradeBars, kMaximumTradeBars));
    const std::int64_t firstBar = settings.meter.barIndex(ppqAt(timing, blockStart));
    const std::int64_t lastBar = settings.meter.barIndex(ppqAt(timing, blockEnd - 1));

    int found = 0;
    for (std::int64_t block = floorDivide(firstBar, length); block <= floorDivide(lastBar, length) && found < capacity;
         ++block)
    {
        if ((block & 1) == 0 || block <= lastTradeBlock)
            continue;
        TradeBlock due;
        due.index = block;
        due.startPpq = settings.meter.barStart(block * length);
        due.endPpq = settings.meter.barStart((block + 1) * length);
        if (sampleAt(timing, due.endPpq) <= blockStart)
            continue;
        blocks[found++] = due;
        lastTradeBlock = block;
    }
    return found;
}

ReactivePhrase& InteractionStage::openPhrase(std::int64_t start, std::int64_t limit, std::int64_t callEnd,
                                             bool interruptible) noexcept
{
    int slotIndex = 0;
    if (phraseCount < kReactivePhrases)
    {
        slotIndex = (phraseOldest + phraseCount) % kReactivePhrases;
        ++phraseCount;
    }
    else
    {
        slotIndex = phraseOldest;
        phraseOldest = (phraseOldest + 1) % kReactivePhrases;
    }
    ReactivePhrase& phrase = phrases[static_cast<std::size_t>(slotIndex)];
    phrase.notes.clear();
    phrase.start = start;
    phrase.limit = limit;
    phrase.callEnd = callEnd;
    phrase.interruptible = interruptible;
    return phrase;
}

bool InteractionStage::developTradeMotif(const PhraseRequest& request, const StageTiming& timing, const TradeBlock& block,
                                         ReactivePhrase& phrase) noexcept
{
    if (!sourceReady(request))
        return false;
    const double span = block.endPpq - block.startPpq;
    const double previousStart = block.startPpq - span;
    int first = -1;
    int last = -1;
    for (int index = 0; index < leads.size(); ++index)
    {
        const double onset = leads.at(index).onPpq;
        if (onset < previousStart - kEpsilon || onset >= block.startPpq - kEpsilon)
            continue;
        first = first < 0 ? index : first;
        last = index;
    }
    if (first < 0)
        return false;

    Capture captured;
    const int firstPitch = capture(*request.source, first, last, previousStart, span, block.startPpq, captured);
    if (captured.size() == 0)
        return false;
    realise(request, timing, captured, firstPitch, block.startPpq, static_cast<std::uint64_t>(block.index), phrase);
    return true;
}

void InteractionStage::addPlannedNote(const PhraseRequest& request, const StageTiming& timing, const PlannedNote& note,
                                      ReactivePhrase& phrase) const noexcept
{
    const double swing = request.settings.swing;
    const std::int64_t offset = shiftSamples(request, timing, note.ppq);
    ReactiveNote reactive;
    reactive.on = sampleAt(timing, swingWarp(note.ppq, swing)) + offset;
    reactive.off = std::max(sampleAt(timing, swingWarp(note.ppq + static_cast<double>(note.length), swing)) + offset,
                            reactive.on + 1);
    reactive.pitch = note.note;
    reactive.velocity = note.velocity;
    reactive.beats = note.length;
    phrase.notes.push_back(reactive);
}

bool InteractionStage::interrupted(const ReactivePhrase& phrase, std::int64_t sample) const noexcept
{
    return leads.onsetBetween(phrase.callEnd, sample) || leads.soundingAt(sample);
}

void InteractionStage::renderPhrases(const PhraseRequest& request, const StageTiming& timing,
                                     std::int64_t blockStart, std::int64_t blockEnd, bool allowNoteOn,
                                     StageEvents& output) noexcept
{
    for (int order = 0; order < phraseCount; ++order)
    {
        ReactivePhrase& phrase = phrases[static_cast<std::size_t>((phraseOldest + order) % kReactivePhrases)];
        std::int64_t end = phrase.limit;
        for (int later = order + 1; later < phraseCount; ++later)
            end = std::min(end, phrases[static_cast<std::size_t>((phraseOldest + later) % kReactivePhrases)].start);

        for (ReactiveNote& note : phrase.notes)
        {
            if (note.state == ReactiveState::Pending && note.on >= blockStart && note.on < blockEnd)
            {
                const double ppq = ppqAt(timing, note.on);
                PlannedNote ensembleNote;
                ensembleNote.ppq = ppq;
                ensembleNote.length = note.beats;
                ensembleNote.note = note.pitch;
                const int pitch = coordinateEnsemblePitch(request, ensembleNote, ppq, note.pitch, rejections);
                const bool played = allowNoteOn && note.on < end &&
                                    !(phrase.interruptible && interrupted(phrase, note.on)) && pitch >= 0;
                note.state = played ? ReactiveState::Played : ReactiveState::Dropped;
                if (played)
                {
                    note.pitch = static_cast<std::uint8_t>(pitch);
                    output.push_back({note.on, ExpressionEventKind::NoteOn, note.pitch, note.velocity, kRankNoteOn, note.beats});
                }
            }
            if (note.state != ReactiveState::Played)
                continue;
            const std::int64_t off = std::max(std::min(note.off, end), note.on + 1);
            if (off >= blockStart && off < blockEnd)
                output.push_back({off, ExpressionEventKind::NoteOff, note.pitch, 0, kRankNoteOff});
        }
    }
}
}
