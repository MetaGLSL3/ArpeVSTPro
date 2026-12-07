#include "Core/Theory/KeyAnalyzer.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr int kFourthUp = 5;
constexpr int kFifthDown = 7;
constexpr int kSupertonicInterval = 2;
constexpr int kNegativeInfinity = -1000000;

bool isFourthUp(const Chord& from, const Chord& to) noexcept
{
    return to.root == pitchClassOf(from.root + kFourthUp);
}

int mostFrequentDominantRoot(const Chord* chords, int count) noexcept
{
    std::array<int, kPitchClasses> counts{};
    for (int index = 0; index < count; ++index)
        if (chords[index].quality == ChordQuality::Dominant7)
            ++counts[chords[index].root];

    int best = 0;
    for (int root = 0; root < kPitchClasses; ++root)
        if (counts[static_cast<std::size_t>(root)] > counts[static_cast<std::size_t>(best)])
            best = root;

    for (int index = 0; index < count; ++index)
        if (chords[index].quality == ChordQuality::Dominant7 &&
            counts[chords[index].root] == counts[static_cast<std::size_t>(best)])
            return chords[index].root;
    return best;
}

std::uint8_t confidenceFor(const Chord* chords, const Key* keys, int count, int index, Key selected) noexcept
{
    const int selectedScore = KeyAnalyzer::score(chords, count, index, selected);
    int runnerUp = kNegativeInfinity;
    for (int keyIndex = 0; keyIndex < kKeyCount; ++keyIndex)
    {
        const Key candidate = KeyAnalyzer::keyOfIndex(keyIndex);
        if (candidate == selected)
            continue;
        const int candidateScore = KeyAnalyzer::score(chords, count, index, candidate);
        if (candidateScore > selectedScore)
            return 0;
        runnerUp = std::max(runnerUp, candidateScore);
    }

    int margin = selectedScore - runnerUp;
    if (index > 0 && index + 1 < count && keys[index - 1] == selected && keys[index + 1] == selected)
        margin += KeyAnalyzer::kChangeCost;
    if (margin <= 0)
        return 0;
    const int denominator = std::max(1, std::abs(selectedScore));
    return static_cast<std::uint8_t>(std::min(100, margin * 100 / denominator));
}
}

Key KeyAnalyzer::keyOfIndex(int keyIndex) noexcept
{
    return Key{static_cast<std::uint8_t>(keyIndex % kPitchClasses), keyIndex >= kPitchClasses};
}

int KeyAnalyzer::score(const Chord* chords, int count, int index, Key key) noexcept
{
    const std::uint16_t inKey = keyScaleMask(key);
    const int first = std::max(0, index - kWindowRadius);
    const int last = std::min(count - 1, index + kWindowRadius);
    int total = 0;

    for (int position = first; position <= last; ++position)
    {
        const Chord& chord = chords[position];
        const std::uint16_t tones = pitchClassMask(chord);
        for (int pitchClass = 0; pitchClass < kPitchClasses; ++pitchClass)
        {
            if ((tones >> pitchClass & 1u) == 0)
                continue;
            total += (inKey >> pitchClass & 1u) != 0 ? kChordToneInKey : kChordToneOutOfKey;
        }

        if (chord.root == key.root && isTonicQuality(chord.quality, key.minor))
            total += kTonicChord;

        if (position + 1 > last)
            continue;

        const Chord& next = chords[position + 1];
        if (isDominantType(chord.quality) && isFourthUp(chord, next) && next.root == key.root)
            total += kDominantResolution;

        const bool supertonic = chord.quality == ChordQuality::Minor7 || chord.quality == ChordQuality::HalfDiminished;
        if (supertonic && isDominantType(next.quality) && isFourthUp(chord, next) &&
            intervalFromKey(chord, key) == kSupertonicInterval)
            total += kSupertonicDominant;
    }
    return total;
}

void KeyAnalyzer::chooseKeys(const Chord* chords, int count, int changeCost, Key* keys) noexcept
{
    if (count <= 0)
        return;

    if (ChordFunctionAnalyzer::isBluesLike(chords, count))
    {
        const Key blues{static_cast<std::uint8_t>(mostFrequentDominantRoot(chords, count)), false};
        std::fill(keys, keys + count, blues);
        return;
    }

    std::array<std::array<int, kKeyCount>, kMaxChords> best{};
    std::array<std::array<std::uint8_t, kKeyCount>, kMaxChords> previous{};

    for (int index = 0; index < count; ++index)
    {
        const auto row = static_cast<std::size_t>(index);
        int bestEarlier = kNegativeInfinity;
        int bestEarlierKey = 0;
        if (index > 0)
        {
            for (int key = 0; key < kKeyCount; ++key)
            {
                if (best[row - 1][static_cast<std::size_t>(key)] > bestEarlier)
                {
                    bestEarlier = best[row - 1][static_cast<std::size_t>(key)];
                    bestEarlierKey = key;
                }
            }
        }

        for (int key = 0; key < kKeyCount; ++key)
        {
            const auto column = static_cast<std::size_t>(key);
            int carried = 0;
            int from = key;
            if (index > 0)
            {
                carried = best[row - 1][column];
                if (bestEarlier - changeCost > carried)
                {
                    carried = bestEarlier - changeCost;
                    from = bestEarlierKey;
                }
            }
            best[row][column] = carried + score(chords, count, index, keyOfIndex(key));
            previous[row][column] = static_cast<std::uint8_t>(from);
        }
    }

    const auto lastRow = static_cast<std::size_t>(count - 1);
    int key = 0;
    for (int candidate = 1; candidate < kKeyCount; ++candidate)
        if (best[lastRow][static_cast<std::size_t>(candidate)] > best[lastRow][static_cast<std::size_t>(key)])
            key = candidate;

    for (int index = count - 1; index >= 0; --index)
    {
        keys[index] = keyOfIndex(key);
        key = previous[static_cast<std::size_t>(index)][static_cast<std::size_t>(key)];
    }
}

HarmonicAnalysis KeyAnalyzer::analyze(const Progression& progression) noexcept
{
    HarmonicAnalysis analysis;
    const int count = static_cast<int>(progression.slots.size());
    analysis.chordCount = static_cast<std::uint16_t>(count);
    if (count == 0)
        return analysis;

    std::array<Chord, kMaxChords> chords{};
    for (int index = 0; index < count; ++index)
        chords[static_cast<std::size_t>(index)] = progression.slots[static_cast<std::size_t>(index)].chord;

    analysis.bluesLike = ChordFunctionAnalyzer::isBluesLike(chords.data(), count);
    chooseKeys(chords.data(), count, kChangeCost, analysis.keys.data());

    for (int index = 0; index < count; ++index)
    {
        const auto position = static_cast<std::size_t>(index);
        analysis.keyConfidence[position] =
            analysis.bluesLike
                ? 100
                : confidenceFor(chords.data(), analysis.keys.data(), count, index, analysis.keys[position]);
        const int nextIndex = (index + 1) % count;
        const Chord* next = count > 1 ? &chords[static_cast<std::size_t>(nextIndex)] : nullptr;
        ChordFunction function =
            ChordFunctionAnalyzer::describe(chords[position], analysis.keys[position], next, analysis.bluesLike);
        const bool resolves = function.secondaryDominant || function.tritoneSubstitute || function.backdoorDominant ||
                              (next != nullptr && isDominantType(chords[position].quality) &&
                               pitchClassOf(chords[position].root - next->root) == kFifthDown);
        function.resolvesTo = resolves ? static_cast<std::int16_t>(nextIndex) : static_cast<std::int16_t>(-1);
        analysis.functions[position] = function;
    }
    return analysis;
}

void LiveKeyTracker::reset() noexcept
{
    count = 0;
    current = Key{};
}

void LiveKeyTracker::push(const Chord& chord) noexcept
{
    if (count == KeyAnalyzer::kLiveWindow)
    {
        std::copy(history.begin() + 1, history.end(), history.begin());
        --count;
    }
    history[static_cast<std::size_t>(count++)] = chord;

    std::array<Key, KeyAnalyzer::kLiveWindow> keys{};
    KeyAnalyzer::chooseKeys(history.data(), count, KeyAnalyzer::kLiveChangeCost, keys.data());
    current = keys[static_cast<std::size_t>(count - 1)];
}
}
