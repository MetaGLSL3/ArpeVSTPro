#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "Core/Theory/Chord.h"

namespace arpe
{
struct ChordParseError
{
    std::string token;
    std::size_t position;
};

struct ProgressionParseResult
{
    Progression progression;
    std::optional<ChordParseError> error;
};

class ChordParser
{
public:
    static ProgressionParseResult parseProgression(std::string_view text);
    static std::optional<ChordSlot> parseChordSlot(std::string_view token);
    static std::string formatChord(const Chord& chord);
    static std::string formatChordSlot(const ChordSlot& slot);
    static std::string formatProgression(const Progression& progression);
    static std::optional<ChordSlot> parseSlotSuffix(std::string_view token, std::size_t cursor, int root,
                                                    ChordQuality quality);
    static std::string formatSlotSuffix(const ChordSlot& slot);
    static ChordQuality readQualitySymbol(std::string_view text, std::size_t& cursor) noexcept;
    static std::optional<int> readNote(std::string_view text, std::size_t& cursor) noexcept;
    static bool isSpace(char character) noexcept;
};
}
