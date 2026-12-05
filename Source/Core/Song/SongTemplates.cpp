#include "Core/Song/SongTemplates.h"

#include <algorithm>
#include <array>
#include <cstddef>

#include "Core/Random.h"
#include "Core/Theory/ProgressionScript.h"

namespace arpe
{
namespace
{
struct TemplateCell
{
    std::array<std::string_view, SongTemplates::kMaximumVariants> variants;
};

using StyleTemplates = std::array<TemplateCell, kSectionTypeCount>;

constexpr std::array<StyleTemplates, kImprovStyleCount> kTemplates{{
    {{
        {{"Imaj7 vi7 ii7 V7 Imaj7", "Imaj7:2 vi7:2 ii7:2 V7:2 Imaj7:8"}},
        {{"Imaj7 vi7 ii7 V7", "iii7 vi7 ii7 V7"}},
        {{"ii7 V7 ii7 V7", "IVmaj7 iv7 iii7 vi7 ii7 V7"}},
        {{"ii7 V7 Imaj7:8", "Imaj7 III7 vi7 II7 ii7 V7 Imaj7:8"}},
        {{"III7:8 vi7:8 II7:8 ii7 V7", "IVmaj7:8 iv7:8 iii7 vi7 ii7 V7"}},
        {{"Imaj7 vi7 ii7 V7", "ii7 V7 Imaj7 vi7"}},
        {{"ii7 V7", "Imaj7 vi7"}},
        {{"Imaj7 ii7 V7 bII7 Imaj7:8", "Imaj7 vi7 ii7 V7 Imaj7:8"}},
    }},
    {{
        {{"Imaj7 IVmaj7 iii7 vi7 ii7 V7 Imaj7:8", "Imaj7:8 IVmaj7:8 Imaj7:8"}},
        {{"Imaj7 iii7 vi7 IVmaj7", "Imaj7 vi7 IVmaj7 V7"}},
        {{"IVmaj7 V7 iii7 vi7", "ii7 iii7 IVmaj7 V7"}},
        {{"IVmaj7 V7 iii7 vi7 ii7 V7 Imaj7:8", "Imaj7 III7 vi7 IVmaj7 iv7 Imaj7:8"}},
        {{"vi7 iii7 IVmaj7 V7", "IVmaj7 iv7 iii7 vi7 II7 V7"}},
        {{"Imaj7 vi7 ii7 V7", "Imaj7 iii7 IVmaj7 V7"}},
        {{"IVmaj7:8 Imaj7:8", "vi7:8 IVmaj7:8"}},
        {{"Imaj7 IVmaj7 iv7 Imaj7:8", "Imaj7:8 IVmaj7 Imaj7"}},
    }},
    {{
        {{"I7", "I7:8"}},
        {{"I7:16 IV7:8 I7:8 V7 IV7 I7 V7", "I7:16 IV7:8 I7:8 ii7 V7 I7 V7"}},
        {{"V7 IV7", "I7 IV7"}},
        {{"I7:16 IV7:8 I7:8 V7 IV7 I7 V7", "I7 IV7 I7:8 IV7:8 I7:8 V7 IV7 I7:8"}},
        {{"I7 IV7", "V7 IV7"}},
        {{"I7 IV7", "V7 IV7"}},
        {{"I7", "I7 IV7"}},
        {{"I7", "I7:8"}},
    }},
    {{
        {{"I bVII I", "I:8 ii:8 I:8"}},
        {{"I:8 bVII:8", "ii:8 I:8"}},
        {{"IV:8 bVII:8", "ii:8 iii:8"}},
        {{"I bVII IV I", "IV:8 I:8"}},
        {{"bVI:8 bVII:8", "IV:8 V:8"}},
        {{"I:8 bVII:8", "I:16"}},
        {{"I:8", "bVII:8 I:8"}},
        {{"I bVII I", "I:8"}},
    }},
    {{
        {{"Imaj7 ii7 V7 Imaj7", "Imaj7:8 II7:8 ii7 V7 Imaj7:8"}},
        {{"Imaj7:8 II7:8 ii7:8 V7:8", "Imaj7 vi7 ii7 V7"}},
        {{"ii7 V7 iii7 vi7", "IVmaj7 iv7 iii7 vi7"}},
        {{"ii7 V7 Imaj7 vi7", "IVmaj7:8 iv7:8 iii7 vi7 ii7 V7"}},
        {{"III7:8 vi7:8 II7:8 V7:8", "IVmaj7 iii7 ii7 bII7 Imaj7"}},
        {{"Imaj7 vi7 ii7 V7", "ii7 V7 Imaj7:8"}},
        {{"ii7 V7", "Imaj7:8 II7:8"}},
        {{"Imaj7 ii7 bII7 Imaj7:8", "Imaj7:8 IVmaj7:8 Imaj7:8"}},
    }},
    {{
        {{"I:8 IV:8 I:8", "I bVII IV I"}},
        {{"I:8 IV:8", "ii7:8 V7:8"}},
        {{"IV V vi V", "bVII:8 IV:8"}},
        {{"IV:8 V:8", "I:8 bVII IV"}},
        {{"bVI:8 bVII:8", "vi:8 V:8"}},
        {{"I:8 IV:8", "ii7:8 V7:8"}},
        {{"I:16", "IV:8"}},
        {{"I bVII I", "I:8 IV I"}},
    }},
    {{
        {{"I IV I V", "I"}},
        {{"I V vi IV", "vi IV I V"}},
        {{"ii IV V V", "IV V vi V"}},
        {{"IV I V vi", "I V vi IV"}},
        {{"vi V IV V", "IV iii vi V"}},
        {{"I V vi IV", "vi IV I V"}},
        {{"vi", "I"}},
        {{"IV I", "I"}},
    }},
    {{
        {{"I bVII IV I", "I:8 V:8 I"}},
        {{"I bVII IV I", "I V IV I"}},
        {{"IV V IV V", "bVI bVII bVI bVII"}},
        {{"I bVII bVI bVII", "I bIII IV I"}},
        {{"bVI bVII I I", "IV:8 V:8"}},
        {{"I bVII IV I", "I bVI bVII I"}},
        {{"I:8", "bVI:8 bVII:8"}},
        {{"I bVII IV I", "I:16"}},
    }},
    {{
        {{"Imaj7:8 IVmaj7:8 Imaj7:16", "Imaj7:16"}},
        {{"Imaj7:8 vi7:8", "IVmaj7:8 Imaj7:8"}},
        {{"ii7:8 IVmaj7:8", "vi7:8 iii7:8"}},
        {{"IVmaj7:8 Imaj7:8", "vi7:8 IVmaj7:8 Imaj7:8 iii7:8"}},
        {{"bVI:8 IVmaj7:8", "ii7:8 vi7:8"}},
        {{"Imaj7:8 IVmaj7:8", "vi7:8 ii7:8"}},
        {{"IVmaj7:16", "vi7:16"}},
        {{"Imaj7:8 IVmaj7:8 Imaj7:8", "Imaj7:16"}},
    }},
    {{
        {{"I IV V I", "I V I"}},
        {{"I IV V I", "I vi IV V"}},
        {{"ii V iii vi", "IV V iii vi"}},
        {{"I vi IV V", "IV V iii vi ii V I:8"}},
        {{"vi iii IV I ii V", "vi II7 V:8"}},
        {{"I IV viidim iii vi ii V I", "I vi ii V"}},
        {{"vi:8", "IV:8 V:8"}},
        {{"I IV V I", "I IV iv I"}},
    }},
    {{
        {{"I bVI bVII I", "I:8 bVI:8 I:8"}},
        {{"vi:8 IV:8 I:8 V:8", "I bVI bIII bVII"}},
        {{"bVI:8 bVII:8", "IV:8 V:8"}},
        {{"I V vi iii IV I IV V", "bVI bVII I:8"}},
        {{"bVI bIII bVII IV", "iv:8 bVI:8"}},
        {{"vi IV I V", "I bVII bVI bVII"}},
        {{"vi:16", "bVI:8 IV:8"}},
        {{"I bVI bVII I:8", "I IV iv I:8"}},
    }},
    {{
        {{"Imaj7 vi7 IVmaj7 Imaj7", "Imaj7:8 iii7:8 Imaj7"}},
        {{"IVmaj7 iii7 ii7 Imaj7", "ii7 V7 Imaj7 vi7"}},
        {{"IVmaj7 iv7 iii7 vi7", "ii7 iii7 IVmaj7 V7"}},
        {{"IVmaj7 iii7 vi7 Imaj7", "ii7 V7 iii7 vi7"}},
        {{"IVmaj7:8 iv7:8", "III7:8 vi7:8"}},
        {{"IVmaj7 iii7 ii7 Imaj7", "ii7 V7 Imaj7:8"}},
        {{"IVmaj7:8", "ii7:8 Imaj7:8"}},
        {{"Imaj7 IVmaj7 iv7 Imaj7", "Imaj7:16"}},
    }},
}};

struct FinalChorus
{
    ImprovStyle style;
    std::string_view script;
};

constexpr std::array<FinalChorus, 2> kFinalChoruses{{
    {ImprovStyle::Bebop, "ii7 V7 bII7 Imaj7:8"},
    {ImprovStyle::Rock, "bVI bVII I:8"},
}};

constexpr double kBeatEpsilon = 1.0e-6;
constexpr std::uint64_t kFirstRepeat = 0;

const TemplateCell& cellOf(ImprovStyle style, SectionType section) noexcept
{
    return kTemplates[static_cast<std::size_t>(style)][static_cast<std::size_t>(section)];
}

std::string_view finalChorusOf(ImprovStyle style) noexcept
{
    for (const auto& entry : kFinalChoruses)
        if (entry.style == style)
            return entry.script;
    return {};
}

ChordQuality triadOf(ChordQuality seventh) noexcept
{
    switch (seventh)
    {
    case ChordQuality::Major7:
    case ChordQuality::Dominant7:
        return ChordQuality::Major;
    case ChordQuality::Minor7:
    case ChordQuality::MinorMajor7:
        return ChordQuality::Minor;
    case ChordQuality::HalfDiminished:
    case ChordQuality::Diminished7:
        return ChordQuality::Diminished;
    default:
        break;
    }
    return seventh;
}

int majorDegreeOf(int pitchClass, const DiatonicChords& major) noexcept
{
    for (std::size_t degree = 0; degree < major.size(); ++degree)
        if (major[degree].root == pitchClass)
            return static_cast<int>(degree);
    return -1;
}

std::uint8_t transposedPitch(int pitchClass, int root) noexcept
{
    return static_cast<std::uint8_t>((pitchClass + root) % kPitchClasses);
}

ChordSlot slotInKey(const ChordSlot& slot, SongKey key, const DiatonicChords& major, const DiatonicChords& mode)
{
    ChordSlot result = slot;
    const auto& chord = slot.chord;
    const int degree = majorDegreeOf(chord.root, major);
    const bool slashed = chord.bass != chord.root;
    if (degree >= 0)
    {
        const auto& diatonic = major[static_cast<std::size_t>(degree)];
        const bool seventh = chord.quality == diatonic.quality;
        if (seventh || chord.quality == triadOf(diatonic.quality))
        {
            const auto& target = mode[static_cast<std::size_t>(degree)];
            result.chord.root = target.root;
            result.chord.quality = seventh ? target.quality : triadOf(target.quality);
            result.chord.bass = slashed ? transposedPitch(chord.bass, key.root) : target.root;
            return result;
        }
    }
    result.chord.root = transposedPitch(chord.root, key.root);
    result.chord.bass = transposedPitch(chord.bass, key.root);
    return result;
}
}

int SongTemplates::variantCount(ImprovStyle style, SectionType section) noexcept
{
    const auto& cell = cellOf(style, section);
    return static_cast<int>(std::count_if(cell.variants.begin(), cell.variants.end(),
                                          [](std::string_view variant) { return !variant.empty(); }));
}

bool SongTemplates::hasFinalChorus(ImprovStyle style) noexcept
{
    return !finalChorusOf(style).empty();
}

int SongTemplates::finalChorusVariant(ImprovStyle style) noexcept
{
    return variantCount(style, SectionType::Chorus);
}

std::string_view SongTemplates::script(ImprovStyle style, SectionType section, int variant) noexcept
{
    if (section == SectionType::Chorus && variant == finalChorusVariant(style) && hasFinalChorus(style))
        return finalChorusOf(style);
    const int count = variantCount(style, section);
    if (count == 0)
        return {};
    return cellOf(style, section).variants[static_cast<std::size_t>(std::clamp(variant, 0, count - 1))];
}

int SongTemplates::pick(ImprovStyle style, SectionType section, int repeatIndex, std::uint64_t seed,
                        int repeatCount) noexcept
{
    const bool lastChorus = section == SectionType::Chorus && repeatCount > 1 && repeatIndex == repeatCount - 1;
    if (lastChorus && hasFinalChorus(style))
        return finalChorusVariant(style);
    const auto count = static_cast<std::uint64_t>(std::max(1, variantCount(style, section)));
    return static_cast<int>(Random::mix(seed, static_cast<std::uint64_t>(section), kFirstRepeat) % count);
}

std::string SongTemplates::parseableScript(std::string_view script)
{
    std::string text{kTemplateKey};
    text += script;
    return text;
}

std::vector<ChordSlot> SongTemplates::templateChords(std::string_view script)
{
    const auto parsed = ProgressionScript::parse(parseableScript(script));
    if (parsed.error)
        return {};
    const auto expanded = ProgressionScript::expand(parsed.source);
    if (expanded.error)
        return {};
    const auto& slots = expanded.progression.slots;
    return {slots.begin(), slots.end()};
}

std::vector<ChordSlot> SongTemplates::inKey(const std::vector<ChordSlot>& chords, SongKey key)
{
    const auto major = diatonicChords(SongKey{0, SongMode::Major});
    const auto mode = diatonicChords(key);
    std::vector<ChordSlot> result;
    result.reserve(chords.size());
    for (const auto& slot : chords)
        result.push_back(slotInKey(slot, key, major, mode));
    return result;
}

std::vector<ChordSlot> SongTemplates::fillBeats(const std::vector<ChordSlot>& cycle, double beats)
{
    std::vector<ChordSlot> result;
    if (cycle.empty())
        return result;
    double remaining = beats;
    for (std::size_t index = 0; remaining > kBeatEpsilon; index = (index + 1) % cycle.size())
    {
        auto slot = cycle[index];
        slot.lengthInBeats = static_cast<float>(std::min(static_cast<double>(slot.lengthInBeats), remaining));
        remaining -= static_cast<double>(slot.lengthInBeats);
        result.push_back(slot);
    }
    return result;
}

std::vector<ChordSlot> SongTemplates::sectionChords(ImprovStyle style, SectionType section, int variant, SongKey key,
                                                    int bars, const Meter& meter)
{
    const auto cycle = inKey(templateChords(script(style, section, variant)), key);
    return fillBeats(cycle, static_cast<double>(bars) * meter.beatsPerBar());
}
}
