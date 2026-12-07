#include "Core/Theory/ChordScaleSelector.h"

#include <cstddef>

#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kTonic = 0;
constexpr int kSupertonic = 2;
constexpr int kMediant = 4;
constexpr int kSubdominant = 5;
constexpr int kDominant = 7;
constexpr int kMinorSubmediant = 8;
constexpr int kSubmediant = 9;
constexpr int kFlatSeventh = 10;
constexpr std::uint16_t kBlueIntervals = intervalMask({3, 6, 10});

ScaleType majorChordScale(const Chord& chord, const ChordFunction& function) noexcept
{
    const int interval = function.interval;
    if (chord.quality == ChordQuality::Major7Sharp11)
        return ScaleType::Lydian;
    if (interval == kSubdominant || interval == kMinorSubmediant)
        return ScaleType::Lydian;
    if (chord.quality == ChordQuality::Major && (interval == kDominant || interval == kFlatSeventh))
        return ScaleType::Mixolydian;
    return ScaleType::Ionian;
}

ScaleType minorChordScale(const Chord& chord, const ChordFunction& function, Key key) noexcept
{
    const int interval = function.interval;
    const bool dorianQuality = chord.quality == ChordQuality::Minor7 || chord.quality == ChordQuality::MinorSix;
    const ScaleType fallback = dorianQuality ? ScaleType::Dorian : ScaleType::Aeolian;

    if (key.minor)
    {
        if (interval == kTonic)
            return dorianQuality ? ScaleType::Dorian : ScaleType::Aeolian;
        return interval == kSubdominant ? ScaleType::Dorian : fallback;
    }

    if (interval == kSupertonic)
        return ScaleType::Dorian;
    if (interval == kMediant)
        return ScaleType::Phrygian;
    if (interval == kSubmediant)
        return ScaleType::Aeolian;
    return fallback;
}

ScaleType dominantScale(const Chord& chord, const ChordFunction& function, const Chord* target) noexcept
{
    if (chord.quality == ChordQuality::Altered)
        return ScaleType::Altered;
    if (function.tritoneSubstitute || function.backdoorDominant)
        return ScaleType::LydianDominant;
    if (target != nullptr && isMinorType(target->quality))
        return ScaleType::PhrygianDominant;
    return chord.quality == ChordQuality::Dominant7Flat9 ? ScaleType::HalfWhole : ScaleType::Mixolydian;
}

bool requiresKeyContext(ChordQuality quality) noexcept
{
    switch (quality)
    {
    case ChordQuality::Major:
    case ChordQuality::Six:
    case ChordQuality::Major7:
    case ChordQuality::Minor:
    case ChordQuality::MinorSix:
    case ChordQuality::Minor7:
        return true;
    default:
        return false;
    }
}

ChordScale chordToneFallback(const Chord& chord, std::uint8_t confidence, bool overrideRejected = false) noexcept
{
    ChordScale result;
    result.scale = definitionOf(chord.quality).scale;
    result.mask = pitchClassMask(chord);
    result.confidence = confidence;
    result.selectionSource = ChordScale::SelectionSource::ChordToneFallback;
    result.overrideRejected = overrideRejected;
    return result;
}

bool scaleContainsChordTones(const Chord& chord, ScaleType scale) noexcept
{
    const std::uint16_t mask = transposeMask(scaleIntervalMask(scale), chord.root);
    const std::uint16_t chordTones = pitchClassMask(chord);
    return (mask & chordTones) == chordTones;
}

bool scaleSupportsOverride(const Chord& chord, ScaleType scale) noexcept
{
    const std::uint16_t mask = transposeMask(scaleIntervalMask(scale), chord.root);
    const std::uint16_t essentialTones =
        static_cast<std::uint16_t>((1u << pitchClassOf(chord.root)) | ChordScaleSelector::guideToneMask(chord));
    return (mask & essentialTones) == essentialTones;
}
}

ChordScale ChordScaleSelector::select(const Chord& chord, const ChordFunction& function, Key key,
                                      const Chord* target, std::uint8_t keyConfidence) noexcept
{
    if (requiresKeyContext(chord.quality) && keyConfidence < kMinimumKeyConfidence)
        return chordToneFallback(chord, keyConfidence);

    ChordScale result;

    switch (chord.quality)
    {
    case ChordQuality::Diminished:
    case ChordQuality::Diminished7:
        result.scale = ScaleType::WholeHalf;
        break;
    case ChordQuality::Augmented:
        result.scale = ScaleType::WholeTone;
        break;
    case ChordQuality::MinorMajor7:
        result.scale = ScaleType::MelodicMinor;
        break;
    case ChordQuality::Sus2:
    case ChordQuality::Sus4:
    case ChordQuality::Dominant7Sus4:
        result.scale = ScaleType::Mixolydian;
        break;
    case ChordQuality::HalfDiminished:
        result.scale = key.minor && function.interval == kSupertonic ? ScaleType::LocrianNatural2 : ScaleType::Locrian;
        break;
    case ChordQuality::Major:
    case ChordQuality::Six:
    case ChordQuality::Major7:
    case ChordQuality::Major7Sharp11:
        result.scale = majorChordScale(chord, function);
        break;
    case ChordQuality::Minor:
    case ChordQuality::MinorSix:
    case ChordQuality::Minor7:
        result.scale = minorChordScale(chord, function, key);
        break;
    case ChordQuality::Dominant7:
    case ChordQuality::Dominant7Flat9:
    case ChordQuality::Altered:
        result.scale = dominantScale(chord, function, target);
        result.blueNotes = function.bluesDominant;
        break;
    }

    result.mask = transposeMask(scaleIntervalMask(result.scale), chord.root);
    if (!scaleContainsChordTones(chord, result.scale))
        return chordToneFallback(chord, keyConfidence);
    result.confidence = requiresKeyContext(chord.quality) ? keyConfidence : 100;
    return result;
}

ChordScale ChordScaleSelector::select(const ChordSlot& slot, const ChordFunction& function, Key key,
                                      const Chord* target, std::uint8_t keyConfidence) noexcept
{
    ChordScale result = select(slot.chord, function, key, target, keyConfidence);
    if (slot.scale == kAutomaticScale)
        return result;

    if (static_cast<int>(slot.scale) < kScaleTypeCount)
    {
        const auto scale = static_cast<ScaleType>(slot.scale);
        if (scaleSupportsOverride(slot.chord, scale))
        {
            result.scale = scale;
            result.mask = transposeMask(scaleIntervalMask(scale), slot.chord.root);
            result.confidence = 100;
            result.selectionSource = ChordScale::SelectionSource::ExplicitOverride;
            result.overrideRejected = false;
            return result;
        }
    }
    return chordToneFallback(slot.chord, 0, true);
}

std::uint16_t ChordScaleSelector::guideToneMask(const Chord& chord) noexcept
{
    const bool sixth = chord.quality == ChordQuality::Six || chord.quality == ChordQuality::MinorSix;
    const std::uint16_t chordTones = pitchClassMask(chord);
    unsigned mask = 0;
    for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
    {
        if ((chordTones >> pitchClass & 1u) == 0)
            continue;
        const ToneRole role = roleOf(chord, pitchClass);
        if (role == ToneRole::Third || role == ToneRole::Seventh || (sixth && role == ToneRole::Sixth))
            mask |= 1u << pitchClass;
    }
    return static_cast<std::uint16_t>(mask);
}

PitchClassClasses ChordScaleSelector::classify(const Chord& chord, const ChordScale& scale) noexcept
{
    PitchClassClasses classes{};
    const std::uint16_t chordTones = pitchClassMask(chord);
    const std::uint16_t guides = guideToneMask(chord);
    const std::uint16_t blues = transposeMask(kBlueIntervals, chord.root);
    const bool dominant = isDominantType(chord.quality) || chord.quality == ChordQuality::Dominant7Sus4;

    for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
    {
        const auto bit = [&](std::uint16_t mask, int position) { return (mask >> pitchClassOf(position) & 1u) != 0; };
        NoteClass noteClass = NoteClass::Chromatic;

        if (bit(guides, pitchClass))
            noteClass = NoteClass::GuideTone;
        else if (bit(chordTones, pitchClass))
            noteClass = NoteClass::ChordTone;
        else if (scale.blueNotes && bit(blues, pitchClass))
            noteClass = NoteClass::Blue;
        else if (bit(scale.mask, pitchClass))
        {
            if (!dominant && bit(chordTones, pitchClass - 1))
                noteClass = NoteClass::Avoid;
            else
            {
                const ToneRole role = roleOf(chord, pitchClass);
                const bool extension = role == ToneRole::Ninth || role == ToneRole::Eleventh ||
                                       role == ToneRole::Thirteenth;
                noteClass = extension ? NoteClass::Tension : NoteClass::Passing;
            }
        }
        classes[static_cast<std::size_t>(pitchClass)] = noteClass;
    }
    return classes;
}

NoteClass ChordScaleSelector::classOf(const PitchClassClasses& classes, int note) noexcept
{
    return classes[static_cast<std::size_t>(pitchClassOf(note))];
}
}
