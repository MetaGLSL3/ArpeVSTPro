#include "Core/Theory/ChordParser.h"

#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <system_error>

#include "Core/Theory/Note.h"

namespace arpe
{
namespace
{
constexpr float kDefaultLengthInBeats = 4.0f;
constexpr char kSharpSign = '#';
constexpr char kFlatSign = 'b';
constexpr char kBassSeparator = '/';
constexpr char kLengthSeparator = ':';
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
}

std::optional<ChordSlot> ChordParser::parseChordSlot(std::string_view token)
{
    std::size_t cursor = 0;

    const auto root = readNoteName(token, cursor);
    if (!root)
        return std::nullopt;

    const ChordQuality quality = readQuality(token, cursor);
    int bass = *root;

    if (isAt(token, cursor, kBassSeparator))
    {
        ++cursor;
        const auto slashBass = readNoteName(token, cursor);
        if (!slashBass)
            return std::nullopt;
        bass = *slashBass;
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

    const Chord chord{static_cast<std::uint8_t>(*root), static_cast<std::uint8_t>(bass), quality};
    return ChordSlot{chord, length};
}

ProgressionParseResult ChordParser::parseProgression(std::string_view text)
{
    ProgressionParseResult result{};
    std::size_t cursor = 0;

    while (cursor < text.size())
    {
        if (isSeparator(text[cursor]))
        {
            ++cursor;
            continue;
        }

        const std::size_t start = cursor;
        while (cursor < text.size() && !isSeparator(text[cursor]))
            ++cursor;

        const std::string_view token = text.substr(start, cursor - start);
        const auto slot = parseChordSlot(token);

        if (!slot || !result.progression.slots.push_back(*slot))
            return ProgressionParseResult{{}, ChordParseError{std::string(token), start}};
    }

    return result;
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
    std::string text = formatChord(slot.chord);

    if (slot.lengthInBeats != kDefaultLengthInBeats)
    {
        text += kLengthSeparator;
        text += formatLength(slot.lengthInBeats);
    }

    return text;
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
