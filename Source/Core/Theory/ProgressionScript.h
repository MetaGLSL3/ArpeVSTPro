#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Core/Theory/ChordParser.h"
#include "Core/Theory/HarmonicAnalysis.h"

namespace arpe
{
struct ScriptChord
{
    ChordSlot slot{};
    bool roman = false;
    std::optional<Key> key;
    std::size_t position = 0;
    std::string token;
};

struct ScriptGroup
{
    std::vector<ScriptChord> chords;
    int repeats = 1;
};

struct ScriptSection
{
    std::string name;
    std::vector<ScriptGroup> groups;
};

struct ProgressionSource
{
    std::vector<ScriptSection> sections;
    std::vector<std::string> form;
};

struct ScriptParseResult
{
    ProgressionSource source;
    std::optional<ChordParseError> error;
};

inline constexpr int kDiatonicChordCount = 7;

class ProgressionScript
{
public:
    static constexpr int kMaximumRepeats = 16;
    static constexpr std::size_t kMaximumSectionName = 16;

    static ScriptParseResult parse(std::string_view text);
    static ProgressionParseResult expand(const ProgressionSource& source);
    static std::string format(const ProgressionSource& source);

    static ProgressionSource transposed(ProgressionSource source, int semitones);
    static ProgressionSource withNumerals(ProgressionSource source, std::optional<Key> key);
    static bool usesNumerals(const ProgressionSource& source) noexcept;
    static std::optional<Key> declaredKey(const ProgressionSource& source) noexcept;
    static Key analysedKey(const ProgressionSource& source);

    static std::vector<ScriptChord*> chordsOf(ProgressionSource& source);
    static std::vector<const ScriptChord*> chordsOf(const ProgressionSource& source);
    static std::array<ChordSlot, kDiatonicChordCount> diatonicChords(Key key) noexcept;

    static std::string formatKey(Key key);
    static std::string formatNumeral(const ChordSlot& slot, Key key);
    static std::string formatChord(const ScriptChord& chord);
};
}
