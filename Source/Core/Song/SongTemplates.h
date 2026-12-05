#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Song/SongTypes.h"
#include "Core/Theory/Chord.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
class SongTemplates
{
  public:
    static constexpr int kMaximumVariants = 2;
    static constexpr int kMinimumChords = 1;
    static constexpr int kMaximumChords = 8;
    static constexpr std::string_view kTemplateKey = "key=C ";

    static int variantCount(ImprovStyle style, SectionType section) noexcept;
    static bool hasFinalChorus(ImprovStyle style) noexcept;
    static int finalChorusVariant(ImprovStyle style) noexcept;
    static std::string_view script(ImprovStyle style, SectionType section, int variant) noexcept;
    static int pick(ImprovStyle style, SectionType section, int repeatIndex, std::uint64_t seed,
                    int repeatCount) noexcept;

    static std::string parseableScript(std::string_view script);
    static std::vector<ChordSlot> templateChords(std::string_view script);
    static std::vector<ChordSlot> inKey(const std::vector<ChordSlot>& chords, SongKey key);
    static std::vector<ChordSlot> fillBeats(const std::vector<ChordSlot>& cycle, double beats);
    static std::vector<ChordSlot> sectionChords(ImprovStyle style, SectionType section, int variant, SongKey key,
                                                int bars, const Meter& meter);
};
}
