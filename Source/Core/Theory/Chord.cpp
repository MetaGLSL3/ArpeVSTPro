#include "Core/Theory/Chord.h"

#include <cstddef>

#include "Core/Theory/Note.h"
#include "Core/Theory/Scale.h"

namespace arpe
{
namespace
{
constexpr int kUnison = 0;
constexpr int kMinorSecond = 1;
constexpr int kMajorSecond = 2;
constexpr int kMinorThird = 3;
constexpr int kMajorThird = 4;
constexpr int kPerfectFourth = 5;
constexpr int kTritone = 6;
constexpr int kPerfectFifth = 7;
constexpr int kMinorSixth = 8;
constexpr int kMajorSixth = 9;

constexpr int kGuideTonePriority = 0;
constexpr int kSeventhPriority = 1;
constexpr int kRootPriority = 2;
constexpr int kTensionPriority = 3;
constexpr int kFifthPriority = 4;

bool containsInterval(const ChordQualityDefinition& definition, int interval) noexcept
{
    for (std::size_t index = 0; index < definition.toneCount; ++index)
        if (definition.tones[index] == interval)
            return true;
    return false;
}

int pitchClassOfInterval(const Chord& chord, int interval) noexcept
{
    return pitchClassOf(chord.root + interval);
}

int priorityOf(ToneRole role) noexcept
{
    switch (role)
    {
    case ToneRole::Second:
    case ToneRole::Third:
    case ToneRole::Fourth:
        return kGuideTonePriority;
    case ToneRole::Sixth:
    case ToneRole::Seventh:
        return kSeventhPriority;
    case ToneRole::Root:
        return kRootPriority;
    case ToneRole::Ninth:
    case ToneRole::Eleventh:
    case ToneRole::Thirteenth:
        return kTensionPriority;
    case ToneRole::Fifth:
        return kFifthPriority;
    }
    return kFifthPriority;
}
}

std::uint16_t pitchClassMask(const Chord& chord) noexcept
{
    const auto& definition = definitionOf(chord.quality);
    unsigned mask = 0;
    for (std::size_t index = 0; index < definition.toneCount; ++index)
        mask |= 1u << pitchClassOfInterval(chord, definition.tones[index]);
    return static_cast<std::uint16_t>(mask);
}

std::uint16_t scaleMask(const Chord& chord) noexcept
{
    return transposeMask(scaleIntervalMask(definitionOf(chord.quality).scale), chord.root);
}

std::uint16_t tensionMask(const Chord& chord) noexcept
{
    return transposeMask(definitionOf(chord.quality).tensionMask, chord.root);
}

std::uint16_t avoidMask(const Chord& chord) noexcept
{
    return transposeMask(definitionOf(chord.quality).avoidMask, chord.root);
}

ToneRole roleOf(const Chord& chord, int pitchClass) noexcept
{
    const auto& definition = definitionOf(chord.quality);
    const int interval = pitchClassOf(pitchClass - chord.root);
    const bool isChordTone = containsInterval(definition, interval);

    switch (interval)
    {
    case kUnison:
        return ToneRole::Root;
    case kMinorSecond:
        return ToneRole::Ninth;
    case kMajorSecond:
        return isChordTone ? ToneRole::Second : ToneRole::Ninth;
    case kMinorThird:
        return isChordTone ? ToneRole::Third : ToneRole::Ninth;
    case kMajorThird:
        return ToneRole::Third;
    case kPerfectFourth:
        return isChordTone ? ToneRole::Fourth : ToneRole::Eleventh;
    case kTritone:
        return isChordTone && !containsInterval(definition, kPerfectFifth) ? ToneRole::Fifth : ToneRole::Eleventh;
    case kPerfectFifth:
        return ToneRole::Fifth;
    case kMinorSixth:
        return isChordTone && chord.quality == ChordQuality::Augmented ? ToneRole::Fifth : ToneRole::Thirteenth;
    case kMajorSixth:
        if (!isChordTone)
            return ToneRole::Thirteenth;
        return chord.quality == ChordQuality::Diminished7 ? ToneRole::Seventh : ToneRole::Sixth;
    default:
        return ToneRole::Seventh;
    }
}

ChordTones requiredTones(const Chord& chord) noexcept
{
    const auto& definition = definitionOf(chord.quality);
    ChordTones ordered;

    for (int priority = kGuideTonePriority; priority <= kFifthPriority; ++priority)
    {
        for (std::size_t index = 0; index < definition.toneCount; ++index)
        {
            const int pitchClass = pitchClassOfInterval(chord, definition.tones[index]);
            if (priorityOf(roleOf(chord, pitchClass)) == priority)
                ordered.push_back(static_cast<std::uint8_t>(pitchClass));
        }
    }

    return ordered;
}
}
