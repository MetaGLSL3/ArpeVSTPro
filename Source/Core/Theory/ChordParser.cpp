#include "Core/Theory/ChordParser.h"

#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <system_error>

#include "Core/Theory/Note.h"
#include "Core/Theory/ProgressionScript.h"
#include "Core/Theory/Scale.h"

namespace arpe
{
namespace
{
constexpr float kDefaultLengthInBeats = 4.0f;
constexpr char kSharpSign = '#';
constexpr char kFlatSign = 'b';
constexpr char kBassSeparator = '/';
constexpr char kLengthSeparator = ':';
constexpr char kScaleOpen = '(';
constexpr char kScaleClose = ')';
constexpr char kBarSeparator = '|';
constexpr char kTokenSeparator = ' ';
constexpr std::size_t kFormattedNumberCapacity = 32;

std::optional<int> naturalPitchClass(char letter) noexcept
{
    switch (letter)
    {
    case 'C':
        return 0;
    case 'D':
        return 2;
    case 'E':
        return 4;
    case 'F':
        return 5;
    case 'G':
        return 7;
    case 'A':
        return 9;
    case 'B':
        return 11;
    default:
        return std::nullopt;
    }
}

bool isAt(std::string_view text, std::size_t cursor, char expected) noexcept
{
    return cursor < text.size() && text[cursor] == expected;
}

std::optional<int> readNoteName(std::string_view text, std::size_t& cursor) noexcept
{
    if (cursor >= text.size())
        return std::nullopt;

    const auto natural = naturalPitchClass(text[cursor]);
    if (!natural)
        return std::nullopt;

    ++cursor;
    int pitchClass = *natural;

    if (isAt(text, cursor, kSharpSign))
    {
        ++pitchClass;
        ++cursor;
    }
    else if (isAt(text, cursor, kFlatSign))
    {
        --pitchClass;
        ++cursor;
    }

    return pitchClassOf(pitchClass);
}

ChordQuality readQuality(std::string_view text, std::size_t& cursor) noexcept
{
    const std::string_view remaining = text.substr(cursor);
    auto longest = ChordQuality::Major;
    std::size_t longestLength = 0;

    for (std::size_t index = 0; index < kChordQualities.size(); ++index)
    {
        const std::string_view symbol = kChordQualities[index].symbol;
        if (symbol.size() > longestLength && remaining.starts_with(symbol))
        {
            longest = static_cast<ChordQuality>(index);
            longestLength = symbol.size();
        }
    }

    cursor += longestLength;
    return longest;
}

std::optional<float> readLength(std::string_view text) noexcept
{
    float length = 0.0f;
    const char* const first = text.data();
    const char* const last = text.data() + text.size();
    const auto [end, error] = std::from_chars(first, last, length);

    if (error != std::errc{} || end != last || !std::isfinite(length) || length <= 0.0f)
        return std::nullopt;

    return length;
}

std::string formatLength(float length)
{
    std::array<char, kFormattedNumberCapacity> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), length);
    return std::string(buffer.data(), result.ptr);
}

bool isSeparator(char character) noexcept
{
    return character == kBarSeparator || std::isspace(static_cast<unsigned char>(character)) != 0;
}

std::optional<std::uint8_t> readScale(std::string_view text, std::size_t& cursor) noexcept
{
    const auto close = text.find(kScaleClose, cursor + 1);
    if (close == std::string_view::npos)
        return std::nullopt;
    const auto scale = scaleFromName(text.substr(cursor + 1, close - cursor - 1));
    if (!scale)
        return std::nullopt;
    cursor = close + 1;
    return static_cast<std::uint8_t>(*scale);
}
}

std::optional<ChordSlot> ChordParser::parseSlotSuffix(std::string_view token, std::size_t cursor, int root,
                                                      ChordQuality quality)
{
    int bass = root;

    if (isAt(token, cursor, kBassSeparator))
    {
        ++cursor;
        const auto slashBass = readNoteName(token, cursor);
        if (!slashBass)
            return std::nullopt;
        bass = *slashBass;
    }

    std::uint8_t scale = kAutomaticScale;

    if (isAt(token, cursor, kScaleOpen))
    {
        const auto parsedScale = readScale(token, cursor);
        if (!parsedScale)
            return std::nullopt;
        scale = *parsedScale;
    }

    float length = kDefaultLengthInBeats;

    if (isAt(token, cursor, kLengthSeparator))
    {
        const auto parsedLength = readLength(token.substr(cursor + 1));
        if (!parsedLength)
            return std::nullopt;
        length = *parsedLength;
        cursor = token.size();
    }

    if (cursor != token.size())
        return std::nullopt;

    const Chord chord{static_cast<std::uint8_t>(pitchClassOf(root)), static_cast<std::uint8_t>(bass), quality};
    return ChordSlot{chord, length, scale};
}

std::string ChordParser::formatSlotSuffix(const ChordSlot& slot)
{
    std::string text;

    if (slot.chord.bass != slot.chord.root)
    {
        text += kBassSeparator;
        text += pitchClassName(slot.chord.bass);
    }

    if (slot.scale != kAutomaticScale)
    {
        text += kScaleOpen;
        text += scaleName(static_cast<ScaleType>(slot.scale));
        text += kScaleClose;
    }

    if (slot.lengthInBeats != kDefaultLengthInBeats)
    {
        text += kLengthSeparator;
        text += formatLength(slot.lengthInBeats);
    }

    return text;
}

ChordQuality ChordParser::readQualitySymbol(std::string_view text, std::size_t& cursor) noexcept
{
    return readQuality(text, cursor);
}

std::optional<ChordSlot> ChordParser::parseChordSlot(std::string_view token)
{
    std::size_t cursor = 0;

    const auto root = readNoteName(token, cursor);
    if (!root)
        return std::nullopt;

    const ChordQuality quality = readQuality(token, cursor);
    return parseSlotSuffix(token, cursor, *root, quality);
}

ProgressionParseResult ChordParser::parseProgression(std::string_view text)
{
    const auto parsed = ProgressionScript::parse(text);
    if (parsed.error)
        return ProgressionParseResult{{}, parsed.error};
    return ProgressionScript::expand(parsed.source);
}

std::string ChordParser::formatChord(const Chord& chord)
{
    std::string text(pitchClassName(chord.root));
    text += definitionOf(chord.quality).symbol;

    if (chord.bass != chord.root)
    {
        text += kBassSeparator;
        text += pitchClassName(chord.bass);
    }
    return text;
}

std::string ChordParser::formatChordSlot(const ChordSlot& slot)
{
    std::string text(pitchClassName(slot.chord.root));
    text += definitionOf(slot.chord.quality).symbol;
    return text + formatSlotSuffix(slot);
}

std::optional<int> ChordParser::readNote(std::string_view text, std::size_t& cursor) noexcept
{
    return readNoteName(text, cursor);
}

bool ChordParser::isSpace(char character) noexcept
{
    return isSeparator(character);
}

std::string ChordParser::formatProgression(const Progression& progression)
{
    std::string text;

    for (const ChordSlot& slot : progression.slots)
    {
        if (!text.empty())
            text += kTokenSeparator;
        text += formatChordSlot(slot);
    }

    return text;
}
}
