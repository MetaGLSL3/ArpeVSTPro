#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>

#include "Core/Constants.h"
#include "Core/Theory/Note.h"
#include "Core/Theory/Scale.h"

namespace arpe
{
enum class ChordQuality : std::uint8_t
{
    Major,
    Minor,
    Diminished,
    Augmented,
    Sus2,
    Sus4,
    Six,
    MinorSix,
    Major7,
    Major7Sharp11,
    Dominant7,
    Dominant7Flat9,
    Altered,
    Dominant7Sus4,
    Minor7,
    MinorMajor7,
    HalfDiminished,
    Diminished7
};

inline constexpr int kChordQualityCount = 18;

struct ChordQualityDefinition
{
    std::string_view symbol;
    std::array<std::int8_t, kMaxChordTones> tones;
    std::uint8_t toneCount;
    ScaleType scale;
    std::uint16_t tensionMask;
    std::uint16_t avoidMask;
};

constexpr ChordQualityDefinition defineQuality(std::string_view symbol, std::initializer_list<int> tones,
                                               ScaleType scale, std::initializer_list<int> tensions,
                                               std::initializer_list<int> avoidNotes) noexcept
{
    ChordQualityDefinition definition{symbol, {}, 0, scale, intervalMask(tensions), intervalMask(avoidNotes)};
    for (const int tone : tones)
        definition.tones[definition.toneCount++] = static_cast<std::int8_t>(tone);
    return definition;
}

inline constexpr std::array<ChordQualityDefinition, kChordQualityCount> kChordQualities{{
    defineQuality("", {0, 4, 7}, ScaleType::Ionian, {2, 9}, {5}),
    defineQuality("m", {0, 3, 7}, ScaleType::Aeolian, {2, 5}, {8}),
    defineQuality("dim", {0, 3, 6}, ScaleType::WholeHalf, {2, 5, 8}, {}),
    defineQuality("aug", {0, 4, 8}, ScaleType::WholeTone, {2, 6}, {}),
    defineQuality("sus2", {0, 2, 7}, ScaleType::Mixolydian, {9}, {}),
    defineQuality("sus4", {0, 5, 7}, ScaleType::Mixolydian, {2, 9}, {4}),
    defineQuality("6", {0, 4, 7, 9}, ScaleType::Ionian, {2}, {5}),
    defineQuality("m6", {0, 3, 7, 9}, ScaleType::Dorian, {2, 5}, {}),
    defineQuality("maj7", {0, 4, 7, 11}, ScaleType::Ionian, {2, 9}, {5}),
    defineQuality("maj7#11", {0, 4, 7, 11, 6}, ScaleType::Lydian, {2, 9}, {}),
    defineQuality("7", {0, 4, 7, 10}, ScaleType::Mixolydian, {2, 9}, {5}),
    defineQuality("7b9", {0, 4, 7, 10, 1}, ScaleType::HalfWhole, {3, 6, 9}, {}),
    defineQuality("7alt", {0, 4, 10, 8}, ScaleType::Altered, {1, 3, 6}, {}),
    defineQuality("7sus4", {0, 5, 7, 10}, ScaleType::Mixolydian, {2, 9}, {4}),
    defineQuality("m7", {0, 3, 7, 10}, ScaleType::Dorian, {2, 5}, {9}),
    defineQuality("mMaj7", {0, 3, 7, 11}, ScaleType::MelodicMinor, {2, 5, 9}, {}),
    defineQuality("m7b5", {0, 3, 6, 10}, ScaleType::LocrianNatural2, {2, 5, 8}, {}),
    defineQuality("dim7", {0, 3, 6, 9}, ScaleType::WholeHalf, {2, 5, 8, 11}, {}),
}};

constexpr const ChordQualityDefinition& definitionOf(ChordQuality quality) noexcept
{
    return kChordQualities[static_cast<std::size_t>(quality)];
}
}
