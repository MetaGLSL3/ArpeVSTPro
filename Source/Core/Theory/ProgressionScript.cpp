#include "Core/Theory/ProgressionScript.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <map>
#include <system_error>

#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr char kFormSeparator = ';';
constexpr char kSectionOpen = '[';
constexpr char kSectionClose = ']';
constexpr char kRepeatMark = 'x';
constexpr char kFlatPrefix = 'b';
constexpr char kSharpPrefix = '#';
constexpr char kMinorKeyMark = 'm';
constexpr char kSpace = ' ';
constexpr std::string_view kKeyPrefix = "key=";
constexpr int kMinimumRepeats = 1;
constexpr int kNumeralCount = 7;
constexpr int kLowerQualityCount = 7;
constexpr float kPaletteChordBeats = 4.0f;

struct Numeral
{
    std::string_view upper;
    std::string_view lower;
    int interval;
};

constexpr std::array<Numeral, kNumeralCount> kNumerals{{
    {"VII", "vii", 11},
    {"III", "iii", 4},
    {"VI", "vi", 9},
    {"IV", "iv", 5},
    {"II", "ii", 2},
    {"V", "v", 7},
    {"I", "i", 0},
}};

constexpr std::array<std::string_view, kPitchClasses> kDegreeNames{
    "I", "bII", "II", "bIII", "III", "IV", "bV", "V", "bVI", "VI", "bVII", "VII"};

struct LowerQuality
{
    std::string_view suffix;
    ChordQuality quality;
};

constexpr std::array<LowerQuality, kLowerQualityCount> kLowerQualities{{
    {"maj7", ChordQuality::MinorMajor7},
    {"m7b5", ChordQuality::HalfDiminished},
    {"dim7", ChordQuality::Diminished7},
    {"dim", ChordQuality::Diminished},
    {"7", ChordQuality::Minor7},
    {"6", ChordQuality::MinorSix},
    {"", ChordQuality::Minor},
}};

constexpr std::array<int, kDiatonicChordCount> kMajorDegrees{0, 2, 4, 5, 7, 9, 11};
constexpr std::array<ChordQuality, kDiatonicChordCount> kMajorQualities{
    ChordQuality::Major7, ChordQuality::Minor7,     ChordQuality::Minor7,        ChordQuality::Major7,
    ChordQuality::Dominant7, ChordQuality::Minor7, ChordQuality::HalfDiminished};
constexpr std::array<int, kDiatonicChordCount> kMinorDegrees{0, 2, 3, 5, 7, 8, 10};
constexpr std::array<ChordQuality, kDiatonicChordCount> kMinorQualities{
    ChordQuality::Minor7,    ChordQuality::HalfDiminished, ChordQuality::Major7,   ChordQuality::Minor7,
    ChordQuality::Dominant7, ChordQuality::Major7,         ChordQuality::Dominant7};

bool isLowerNumeralQuality(ChordQuality quality) noexcept
{
    return std::any_of(kLowerQualities.begin(), kLowerQualities.end(),
                       [quality](const LowerQuality& entry) { return entry.quality == quality; });
}

std::string_view lowerSuffixOf(ChordQuality quality) noexcept
{
    for (const auto& entry : kLowerQualities)
        if (entry.quality == quality)
            return entry.suffix;
    return {};
}

bool isNumeralStart(char character) noexcept
{
    return character == 'I' || character == 'V' || character == 'i' || character == 'v';
}

bool isNumeralToken(std::string_view token) noexcept
{
    if (token.empty())
        return false;
    if ((token[0] == kFlatPrefix || token[0] == kSharpPrefix) && token.size() > 1)
        return isNumeralStart(token[1]);
    return isNumeralStart(token[0]);
}

bool isRepeatToken(std::string_view token) noexcept
{
    return token.size() > 1 && token[0] == kRepeatMark &&
           std::all_of(token.begin() + 1, token.end(),
                       [](char character) { return std::isdigit(static_cast<unsigned char>(character)) != 0; });
}

bool isSectionToken(std::string_view token) noexcept
{
    return token.size() > 2 && token.front() == kSectionOpen && token.back() == kSectionClose;
}

bool isValidSectionName(std::string_view name) noexcept
{
    return !name.empty() && name.size() <= ProgressionScript::kMaximumSectionName &&
           std::all_of(name.begin(), name.end(),
                       [](char character) { return std::isalnum(static_cast<unsigned char>(character)) != 0; });
}

std::optional<int> readCount(std::string_view digits) noexcept
{
    int value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (error != std::errc{} || end != digits.data() + digits.size())
        return std::nullopt;
    return value;
}

std::optional<Key> parseKey(std::string_view text) noexcept
{
    std::size_t cursor = 0;
    const auto root = ChordParser::readNote(text, cursor);
    if (!root)
        return std::nullopt;
    Key key{static_cast<std::uint8_t>(*root), false};
    if (cursor < text.size() && text[cursor] == kMinorKeyMark)
    {
        key.minor = true;
        ++cursor;
    }
    if (cursor != text.size())
        return std::nullopt;
    return key;
}

std::optional<ChordSlot> parseNumeral(std::string_view token, Key key) noexcept
{
    std::size_t cursor = 0;
    int shift = 0;
    if (token[cursor] == kFlatPrefix)
    {
        shift = -1;
        ++cursor;
    }
    else if (token[cursor] == kSharpPrefix)
    {
        shift = 1;
        ++cursor;
    }

    const std::string_view rest = token.substr(cursor);
    for (const auto& numeral : kNumerals)
    {
        const bool upper = rest.starts_with(numeral.upper);
        const bool lower = rest.starts_with(numeral.lower);
        if (!upper && !lower)
            continue;

        cursor += numeral.upper.size();
        ChordQuality quality = ChordQuality::Minor;
        if (upper)
        {
            quality = ChordParser::readQualitySymbol(token, cursor);
        }
        else
        {
            const std::string_view suffix = token.substr(cursor);
            for (const auto& entry : kLowerQualities)
            {
                if (suffix.starts_with(entry.suffix))
                {
                    quality = entry.quality;
                    cursor += entry.suffix.size();
                    break;
                }
            }
        }
        const int root = pitchClassOf(key.root + numeral.interval + shift);
        return ChordParser::parseSlotSuffix(token, cursor, root, quality);
    }
    return std::nullopt;
}

class Parser
{
public:
    explicit Parser(std::string_view source) : text(source) {}

    ScriptParseResult run()
    {
        std::size_t cursor = 0;
        while (cursor < text.size() && !error)
        {
            if (ChordParser::isSpace(text[cursor]))
            {
                ++cursor;
                continue;
            }

            const std::size_t start = cursor;
            if (text[cursor] == kFormSeparator)
                ++cursor;
            else
                while (cursor < text.size() && !ChordParser::isSpace(text[cursor]) && text[cursor] != kFormSeparator)
                    ++cursor;

            read(text.substr(start, cursor - start), start);
        }

        if (!error)
            checkForm();
        if (error)
            return {{}, error};
        return {std::move(result), std::nullopt};
    }

private:
    void read(std::string_view token, std::size_t position)
    {
        if (inForm)
        {
            readFormEntry(token, position);
            return;
        }
        if (token.size() == 1 && token[0] == kFormSeparator)
        {
            inForm = true;
            formSeparator = position;
            return;
        }
        if (isSectionToken(token))
        {
            openSection(token, position);
            return;
        }
        if (token.starts_with(kKeyPrefix))
        {
            const auto key = parseKey(token.substr(kKeyPrefix.size()));
            if (!key)
                fail(token, position);
            currentKey = key;
            return;
        }
        if (isRepeatToken(token))
        {
            closeGroup(token, position);
            return;
        }
        readChord(token, position);
    }

    void readChord(std::string_view token, std::size_t position)
    {
        ScriptChord chord;
        chord.key = currentKey;
        chord.position = position;
        chord.token = std::string(token);

        std::optional<ChordSlot> slot;
        if (isNumeralToken(token))
        {
            chord.roman = true;
            if (currentKey)
                slot = parseNumeral(token, *currentKey);
        }
        else
        {
            slot = ChordParser::parseChordSlot(token);
        }

        if (!slot)
        {
            fail(token, position);
            return;
        }
        chord.slot = *slot;
        currentGroup().chords.push_back(std::move(chord));
    }

    void openSection(std::string_view token, std::size_t position)
    {
        const std::string_view name = token.substr(1, token.size() - 2);
        const bool duplicate = std::any_of(result.sections.begin(), result.sections.end(),
                                           [name](const ScriptSection& section) { return section.name == name; });
        if (!isValidSectionName(name) || duplicate)
        {
            fail(token, position);
            return;
        }
        result.sections.push_back(ScriptSection{std::string(name), {ScriptGroup{}}});
    }

    void closeGroup(std::string_view token, std::size_t position)
    {
        const auto count = readCount(token.substr(1));
        ScriptGroup& group = currentGroup();
        if (!count || *count < kMinimumRepeats || *count > ProgressionScript::kMaximumRepeats ||
            group.chords.empty())
        {
            fail(token, position);
            return;
        }
        group.repeats = *count;
        result.sections.back().groups.push_back(ScriptGroup{});
    }

    void readFormEntry(std::string_view token, std::size_t position)
    {
        if (token.size() == 1 && token[0] == kFormSeparator)
        {
            fail(token, position);
            return;
        }
        result.form.emplace_back(token);
        formPositions.push_back(position);
    }

    void checkForm()
    {
        if (result.form.empty())
            return;
        if (!result.sections.empty() && result.sections.front().name.empty())
        {
            fail(std::string_view(&kFormSeparator, 1), formSeparator);
            return;
        }
        for (std::size_t index = 0; index < result.form.size(); ++index)
        {
            const auto& name = result.form[index];
            const bool known = std::any_of(result.sections.begin(), result.sections.end(),
                                           [&name](const ScriptSection& section) { return section.name == name; });
            if (!known)
            {
                fail(name, formPositions[index]);
                return;
            }
        }
    }

    ScriptGroup& currentGroup()
    {
        if (result.sections.empty())
            result.sections.push_back(ScriptSection{{}, {ScriptGroup{}}});
        return result.sections.back().groups.back();
    }

    void fail(std::string_view token, std::size_t position)
    {
        if (!error)
            error = ChordParseError{std::string(token), position};
    }

    std::string_view text;
    ProgressionSource result;
    std::optional<Key> currentKey;
    std::optional<ChordParseError> error;
    std::vector<std::size_t> formPositions;
    std::size_t formSeparator = 0;
    bool inForm = false;
};

const ScriptSection* sectionNamed(const ProgressionSource& source, const std::string& name) noexcept
{
    for (const auto& section : source.sections)
        if (section.name == name)
            return &section;
    return nullptr;
}

std::vector<const ScriptSection*> playOrder(const ProgressionSource& source)
{
    std::vector<const ScriptSection*> order;
    if (source.form.empty())
    {
        for (const auto& section : source.sections)
            order.push_back(&section);
        return order;
    }
    for (const auto& name : source.form)
        if (const auto* section = sectionNamed(source, name))
            order.push_back(section);
    return order;
}

void append(std::string& text, std::string_view part)
{
    if (!text.empty())
        text += kSpace;
    text += part;
}

Chord shifted(Chord chord, int semitones) noexcept
{
    chord.root = static_cast<std::uint8_t>(pitchClassOf(chord.root + semitones));
    chord.bass = static_cast<std::uint8_t>(pitchClassOf(chord.bass + semitones));
    return chord;
}
}

ScriptParseResult ProgressionScript::parse(std::string_view text)
{
    return Parser(text).run();
}

ProgressionParseResult ProgressionScript::expand(const ProgressionSource& source)
{
    ProgressionParseResult result{};
    for (const auto* section : playOrder(source))
        for (const auto& group : section->groups)
            for (int round = 0; round < group.repeats; ++round)
                for (const auto& chord : group.chords)
                    if (!result.progression.slots.push_back(chord.slot))
                        return ProgressionParseResult{{}, ChordParseError{chord.token, chord.position}};
    return result;
}

std::string ProgressionScript::format(const ProgressionSource& source)
{
    std::string text;
    std::optional<Key> writtenKey;
    for (const auto& section : source.sections)
    {
        if (!section.name.empty())
            append(text, std::string(1, kSectionOpen) + section.name + kSectionClose);
        for (const auto& group : section.groups)
        {
            for (const auto& chord : group.chords)
            {
                if (chord.key && chord.key != writtenKey)
                {
                    append(text, formatKey(*chord.key));
                    writtenKey = chord.key;
                }
                append(text, formatChord(chord));
            }
            if (group.repeats > kMinimumRepeats && !group.chords.empty())
                append(text, std::string(1, kRepeatMark) + std::to_string(group.repeats));
        }
    }
    if (!source.form.empty())
    {
        append(text, std::string(1, kFormSeparator));
        for (const auto& name : source.form)
            append(text, name);
    }
    return text;
}

ProgressionSource ProgressionScript::transposed(ProgressionSource source, int semitones)
{
    for (auto* chord : chordsOf(source))
    {
        chord->slot.chord = shifted(chord->slot.chord, semitones);
        if (chord->key)
            chord->key->root = static_cast<std::uint8_t>(pitchClassOf(chord->key->root + semitones));
    }
    return source;
}

ProgressionSource ProgressionScript::withNumerals(ProgressionSource source, std::optional<Key> key)
{
    for (auto* chord : chordsOf(source))
    {
        chord->roman = key.has_value();
        if (key)
            chord->key = key;
    }
    return source;
}

bool ProgressionScript::usesNumerals(const ProgressionSource& source) noexcept
{
    for (const auto& section : source.sections)
        for (const auto& group : section.groups)
            for (const auto& chord : group.chords)
                if (chord.roman)
                    return true;
    return false;
}

std::optional<Key> ProgressionScript::declaredKey(const ProgressionSource& source) noexcept
{
    for (const auto& section : source.sections)
        for (const auto& group : section.groups)
            for (const auto& chord : group.chords)
                if (chord.key)
                    return chord.key;
    return std::nullopt;
}

Key ProgressionScript::analysedKey(const ProgressionSource& source)
{
    if (const auto declared = declaredKey(source))
        return *declared;

    const auto expanded = expand(source);
    const auto& slots = expanded.progression.slots;
    if (slots.size() == 0)
        return Key{};

    const auto analysis = KeyAnalyzer::analyze(expanded.progression);
    std::map<std::pair<int, bool>, float> weights;
    for (std::size_t index = 0; index < slots.size(); ++index)
    {
        const Key key = analysis.keys[index];
        weights[{key.root, key.minor}] += slots[index].lengthInBeats;
    }
    const auto best = std::max_element(weights.begin(), weights.end(),
                                       [](const auto& a, const auto& b) { return a.second < b.second; });
    return Key{static_cast<std::uint8_t>(best->first.first), best->first.second};
}

std::vector<ScriptChord*> ProgressionScript::chordsOf(ProgressionSource& source)
{
    std::vector<ScriptChord*> chords;
    for (auto& section : source.sections)
        for (auto& group : section.groups)
            for (auto& chord : group.chords)
                chords.push_back(&chord);
    return chords;
}

std::vector<const ScriptChord*> ProgressionScript::chordsOf(const ProgressionSource& source)
{
    std::vector<const ScriptChord*> chords;
    for (const auto& section : source.sections)
        for (const auto& group : section.groups)
            for (const auto& chord : group.chords)
                chords.push_back(&chord);
    return chords;
}

std::array<ChordSlot, kDiatonicChordCount> ProgressionScript::diatonicChords(Key key) noexcept
{
    const auto& degrees = key.minor ? kMinorDegrees : kMajorDegrees;
    const auto& qualities = key.minor ? kMinorQualities : kMajorQualities;
    std::array<ChordSlot, kDiatonicChordCount> chords{};
    for (std::size_t index = 0; index < chords.size(); ++index)
    {
        const auto root = static_cast<std::uint8_t>(pitchClassOf(key.root + degrees[index]));
        chords[index] = ChordSlot{Chord{root, root, qualities[index]}, kPaletteChordBeats};
    }
    return chords;
}

std::string ProgressionScript::formatKey(Key key)
{
    std::string text(kKeyPrefix);
    text += pitchClassName(key.root);
    if (key.minor)
        text += kMinorKeyMark;
    return text;
}

std::string ProgressionScript::formatNumeral(const ChordSlot& slot, Key key)
{
    const auto degree = static_cast<std::size_t>(pitchClassOf(slot.chord.root - key.root));
    std::string text(kDegreeNames[degree]);
    if (isLowerNumeralQuality(slot.chord.quality))
    {
        for (auto& character : text)
            if (character != kFlatPrefix)
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        text += lowerSuffixOf(slot.chord.quality);
    }
    else
    {
        text += definitionOf(slot.chord.quality).symbol;
    }
    return text + ChordParser::formatSlotSuffix(slot);
}

std::string ProgressionScript::formatChord(const ScriptChord& chord)
{
    if (chord.roman && chord.key)
        return formatNumeral(chord.slot, *chord.key);
    return ChordParser::formatChordSlot(chord.slot);
}
}
