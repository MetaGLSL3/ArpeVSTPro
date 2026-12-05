#include "Core/Song/HarmonyPlanner.h"

#include <algorithm>
#include <cmath>

#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/ChordQuality.h"

namespace arpe
{
namespace
{
constexpr int kTonicDegree = 0;
constexpr int kSubdominantDegree = 3;
constexpr int kSubmediantDegree = 5;
constexpr int kMajorSubmediant = 9;
constexpr int kMinorSubmediant = 8;
constexpr int kPlagalMotion = 7;
constexpr int kResolutionMotion = 5;
constexpr int kSemitone = 1;
constexpr int kWholeTone = 2;
constexpr int kSeventhToneCount = 4;
constexpr double kBeatEpsilon = 1.0e-6;

int intervalOf(int pitchClass, int root) noexcept
{
    return ((pitchClass - root) % kPitchClasses + kPitchClasses) % kPitchClasses;
}

std::uint8_t pitchAbove(int root, int interval) noexcept
{
    return static_cast<std::uint8_t>((root + interval) % kPitchClasses);
}

bool isMinorFamily(SongMode mode) noexcept
{
    return mode == SongMode::Minor || mode == SongMode::Dorian;
}

ChordQuality triadOf(ChordQuality quality) noexcept
{
    switch (quality)
    {
    case ChordQuality::Major7:
    case ChordQuality::Dominant7:
        return ChordQuality::Major;
    case ChordQuality::Minor7:
    case ChordQuality::MinorMajor7:
        return ChordQuality::Minor;
    case ChordQuality::HalfDiminished:
    case ChordQuality::Diminished7:
        return ChordQuality::Diminished;
    default:
        break;
    }
    return quality;
}

bool isSeventhChord(const Chord& chord) noexcept
{
    return definitionOf(chord.quality).toneCount >= kSeventhToneCount;
}

Chord chordOn(std::uint8_t root, ChordQuality quality) noexcept
{
    return Chord{root, root, quality};
}

Chord diatonicOn(SongKey key, int degree, bool seventh) noexcept
{
    const auto chord = diatonicChords(key)[static_cast<std::size_t>(degree)];
    return chordOn(chord.root, seventh ? chord.quality : triadOf(chord.quality));
}

bool isDiatonicOn(const Chord& chord, SongKey key, int degree) noexcept
{
    const auto diatonic = diatonicChords(key)[static_cast<std::size_t>(degree)];
    return chord.root == diatonic.root &&
           (chord.quality == diatonic.quality || chord.quality == triadOf(diatonic.quality));
}

bool isDominantRoot(const Chord& chord, SongKey key) noexcept
{
    return intervalOf(chord.root, key.root) == HarmonyPlanner::kDominantInterval;
}

void replaceLast(SectionChords& chords, const Chord& chord, SongKey key)
{
    if (chords.empty())
        return;
    chords.back().slot.chord = chord;
    chords.back().key = key;
}

void holdFinalBar(SectionChords& chords, const Chord& tonic, SongKey key, double beatsPerBar)
{
    double total = 0.0;
    for (const auto& planned : chords)
        total += static_cast<double>(planned.slot.lengthInBeats);
    const double lastBarStart = std::max(0.0, total - beatsPerBar);

    SectionChords kept;
    double position = 0.0;
    for (const auto& planned : chords)
    {
        if (position >= lastBarStart - kBeatEpsilon)
            break;
        auto shortened = planned;
        const double end = position + static_cast<double>(planned.slot.lengthInBeats);
        shortened.slot.lengthInBeats = static_cast<float>(std::min(end, lastBarStart) - position);
        kept.push_back(shortened);
        position = end;
    }
    PlannedChord final{chords.back().slot, key};
    final.slot.chord = tonic;
    final.slot.lengthInBeats = static_cast<float>(total - lastBarStart);
    kept.push_back(final);
    chords = kept;
}

ChordFunction functionOf(const SongChord& chord, const Chord* next, bool blues) noexcept
{
    const Key key{chord.key.root, isMinorFamily(chord.key.mode)};
    return ChordFunctionAnalyzer::describe(chord.chord, key, next, blues);
}
}

CadenceTarget HarmonyPlanner::cadenceRule(SectionType from, std::optional<SectionType> to,
                                          const std::optional<Chord>& nextFirst, SongKey nextKey) noexcept
{
    if (!to)
        return CadenceTarget::Tonic;
    if (*to == SectionType::Breakdown)
        return CadenceTarget::Unchanged;
    if (from == SectionType::Breakdown)
        return CadenceTarget::Dominant;

    switch (from)
    {
    case SectionType::Intro:
        if (*to == SectionType::Verse && nextFirst &&
            (isDiatonicOn(*nextFirst, nextKey, kTonicDegree) || isDiatonicOn(*nextFirst, nextKey, kSubmediantDegree)))
            return CadenceTarget::DominantOrSeventh;
        return CadenceTarget::Unchanged;
    case SectionType::Verse:
        if (*to == SectionType::Chorus)
            return CadenceTarget::Dominant;
        if (*to == SectionType::Verse)
            return CadenceTarget::SeventhOrSubdominant;
        return CadenceTarget::Unchanged;
    case SectionType::PreChorus:
        return *to == SectionType::Chorus ? CadenceTarget::DominantOrSeventh : CadenceTarget::Unchanged;
    case SectionType::Chorus:
        if (*to == SectionType::Verse || *to == SectionType::Outro)
            return CadenceTarget::Tonic;
        if (*to == SectionType::Chorus)
            return CadenceTarget::Dominant;
        if (*to == SectionType::Bridge)
            return CadenceTarget::TonicOrSubdominant;
        return CadenceTarget::Unchanged;
    case SectionType::Bridge:
        return *to == SectionType::Chorus || *to == SectionType::Solo ? CadenceTarget::DominantSeventh
                                                                      : CadenceTarget::Unchanged;
    case SectionType::Solo:
        return *to == SectionType::Chorus || *to == SectionType::Outro ? CadenceTarget::DominantSeventh
                                                                       : CadenceTarget::Unchanged;
    case SectionType::Breakdown:
    case SectionType::Outro:
        break;
    }
    return CadenceTarget::Unchanged;
}

Chord HarmonyPlanner::tonicChord(SongKey key, bool seventh, bool blues) noexcept
{
    if (blues)
        return chordOn(key.root, ChordQuality::Dominant7);
    return diatonicOn(key, kTonicDegree, seventh);
}

Chord HarmonyPlanner::dominantSeventh(SongKey key) noexcept
{
    return chordOn(pitchAbove(key.root, kDominantInterval), ChordQuality::Dominant7);
}

bool HarmonyPlanner::isTonic(const Chord& chord, SongKey key, bool blues) noexcept
{
    if (blues && chord.root == key.root && chord.quality == ChordQuality::Dominant7)
        return true;
    return isDiatonicOn(chord, key, kTonicDegree);
}

bool HarmonyPlanner::satisfies(const Chord& chord, CadenceTarget target, SongKey key, bool blues) noexcept
{
    const bool dominantRoot = isDominantRoot(chord, key);
    switch (target)
    {
    case CadenceTarget::Unchanged:
        return true;
    case CadenceTarget::Dominant:
        return dominantRoot && chord.quality == ChordQuality::Major;
    case CadenceTarget::DominantOrSeventh:
        return dominantRoot && (chord.quality == ChordQuality::Major || chord.quality == ChordQuality::Dominant7);
    case CadenceTarget::DominantSeventh:
        return dominantRoot && chord.quality == ChordQuality::Dominant7;
    case CadenceTarget::Tonic:
        return isTonic(chord, key, blues);
    case CadenceTarget::TonicOrSubdominant:
        return isTonic(chord, key, blues) || isDiatonicOn(chord, key, kSubdominantDegree);
    case CadenceTarget::SeventhOrSubdominant:
        break;
    }
    return (dominantRoot && chord.quality == ChordQuality::Dominant7) || isDiatonicOn(chord, key, kSubdominantDegree);
}

Chord HarmonyPlanner::cadenceChord(CadenceTarget target, SongKey key, const Chord& replaced, bool blues) noexcept
{
    switch (target)
    {
    case CadenceTarget::Unchanged:
        return replaced;
    case CadenceTarget::Dominant:
        return chordOn(pitchAbove(key.root, kDominantInterval), ChordQuality::Major);
    case CadenceTarget::Tonic:
    case CadenceTarget::TonicOrSubdominant:
        return tonicChord(key, isSeventhChord(replaced), blues);
    case CadenceTarget::DominantOrSeventh:
    case CadenceTarget::DominantSeventh:
    case CadenceTarget::SeventhOrSubdominant:
        break;
    }
    return dominantSeventh(key);
}

bool HarmonyPlanner::allowsModulation(const SongSettings& settings) noexcept
{
    const bool form = settings.form != SongForm::TwelveBarBlues && settings.form != SongForm::Aaba;
    const bool style = settings.style == ImprovStyle::Pop || settings.style == ImprovStyle::Rock ||
                       settings.style == ImprovStyle::Cinematic;
    return form && style;
}

void HarmonyPlanner::assignKeyShifts(std::vector<SongSection>& sections, const SongSettings& settings) noexcept
{
    if (!allowsModulation(settings))
        return;
    const int choruses = static_cast<int>(std::count_if(
        sections.begin(), sections.end(), [](const SongSection& s) { return s.type == SectionType::Chorus; }));
    constexpr int kMinimumChorusesForLift = 3;
    for (auto& section : sections)
    {
        const bool bridge = section.type == SectionType::Bridge && settings.form == SongForm::VerseChorusBridge;
        const bool lastChorus = section.type == SectionType::Chorus && choruses >= kMinimumChorusesForLift &&
                                section.repeatIndex == choruses - 1;
        if (bridge || lastChorus)
            section.keyShift = kModulationShift;
    }
}

SongKey HarmonyPlanner::sectionKey(SongKey key, const SongSection& section) noexcept
{
    return SongKey{pitchAbove(key.root, (section.keyShift % kPitchClasses + kPitchClasses) % kPitchClasses), key.mode};
}

void HarmonyPlanner::applyCadences(const std::vector<SongSection>& sections, std::vector<SectionChords>& chords,
                                   SongEnd end, bool blues, double beatsPerBar)
{
    std::vector<std::optional<Chord>> firstChords;
    for (const auto& section : chords)
        firstChords.push_back(section.empty() ? std::nullopt : std::optional<Chord>{section.front().slot.chord});

    for (std::size_t index = 0; index < chords.size() && index < sections.size(); ++index)
    {
        auto& section = chords[index];
        if (section.empty())
            continue;
        const SongKey key = section.back().key;
        const bool last = index + 1 >= chords.size();
        if (last)
        {
            const auto tonic = tonicChord(key, isSeventhChord(section.back().slot.chord), blues);
            if (end == SongEnd::Stop)
                holdFinalBar(section, tonic, key, beatsPerBar);
            else
                replaceLast(section, tonic, key);
            continue;
        }

        const SongKey nextKey = chords[index + 1].empty() ? key : chords[index + 1].front().key;
        if (!(nextKey == key))
        {
            replaceLast(section, dominantSeventh(nextKey), nextKey);
            continue;
        }
        const auto target =
            cadenceRule(sections[index].type, sections[index + 1].type, firstChords[index + 1], nextKey);
        const auto& current = section.back().slot.chord;
        if (!satisfies(current, target, key, blues))
            replaceLast(section, cadenceChord(target, key, current, blues), key);
    }
}

ChordTransition HarmonyPlanner::classify(const SongChord& from, const SongChord& to) noexcept
{
    if (!(from.key == to.key))
        return ChordTransition::Pivot;
    const int motion = intervalOf(to.chord.root, from.chord.root);
    if (motion == 0)
        return ChordTransition::Repeat;
    const int fromInterval = intervalOf(from.chord.root, to.key.root);
    const int toInterval = intervalOf(to.chord.root, to.key.root);
    const int submediant = isMinorFamily(to.key.mode) ? kMinorSubmediant : kMajorSubmediant;
    if (fromInterval == kDominantInterval && toInterval == submediant)
        return ChordTransition::Deceptive;
    if (motion == kResolutionMotion)
        return ChordTransition::DominantResolution;
    if (motion == kPlagalMotion)
        return ChordTransition::Plagal;
    const bool inScale = ((songKeyScaleMask(to.key) >> to.chord.root) & 1u) != 0;
    if (inScale && (motion == kSemitone || motion == kWholeTone))
        return ChordTransition::StepUp;
    if (inScale && (motion == kPitchClasses - kSemitone || motion == kPitchClasses - kWholeTone))
        return ChordTransition::StepDown;
    return ChordTransition::Chromatic;
}

void HarmonyPlanner::annotate(SongPlan& plan) noexcept
{
    const std::size_t count = plan.chords.size();
    for (std::size_t index = 0; index < count; ++index)
    {
        auto& chord = plan.chords[index];
        const Chord next = nextChord(plan, index);
        chord.function = functionOf(chord, &next, plan.blues);
        chord.transition = index == 0 ? ChordTransition::Repeat : classify(plan.chords[index - 1], chord);
    }
}

Chord HarmonyPlanner::nextChord(const SongPlan& plan, std::size_t index) noexcept
{
    const std::size_t count = plan.chords.size();
    if (count == 0)
        return tonicChord(plan.key, false, plan.blues);
    if (index + 1 < count)
        return plan.chords[index + 1].chord;
    switch (plan.end)
    {
    case SongEnd::Loop:
        return plan.chords[0].chord;
    case SongEnd::HoldLastChord:
        return plan.chords[std::min(index, count - 1)].chord;
    case SongEnd::Stop:
        break;
    }
    return tonicChord(plan.key, false, plan.blues);
}

double HarmonyPlanner::beatsUntilChange(const SongPlan& plan, std::size_t index, double beat) noexcept
{
    const std::size_t count = plan.chords.size();
    if (index >= count)
        return 0.0;
    const Chord current = plan.chords[index].chord;
    double beats = static_cast<double>(plan.chords[index].lengthInBeats) - beat;
    const std::size_t limit = plan.end == SongEnd::Loop ? count : count - index - 1;
    for (std::size_t step = 1; step <= limit; ++step)
    {
        const auto& next = plan.chords[(index + step) % count];
        if (!(next.chord == current))
            return beats;
        beats += static_cast<double>(next.lengthInBeats);
    }
    return beats;
}

std::vector<Voicing> HarmonyPlanner::voiceChain(const SongPlan& plan, const VoicingSettings& settings)
{
    std::vector<Voicing> voicings;
    if (plan.chords.size() == 0)
        return voicings;
    VoiceLeader leader;
    voicings.push_back(
        VoiceLeader::initialVoicing(plan.chords[0].chord, settings.voiceCount, settings.low, settings.high));
    for (std::size_t index = 1; index < plan.chords.size(); ++index)
    {
        const VoiceLeadingRequest request{
            voicings.back(), plan.chords[index - 1].chord, plan.chords[index].chord, settings.low,     settings.high,
            settings.mode,   settings.temperature,         settings.seed + index,    kSongRegisterPull};
        voicings.push_back(leader.solve(request).target);
    }
    return voicings;
}
}
