#include "Core/Song/SongBuilder.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "Core/Song/HarmonyPlanner.h"
#include "Core/Song/SectionProfile.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/TransitionPlanner.h"
#include "Core/Song/SongTemplates.h"
#include "Core/Theory/ProgressionScript.h"

namespace arpe
{
namespace
{
constexpr std::array<SectionLimits, kSectionTypeCount> kLimits{{
    {2, 16},
    {4, 32},
    {2, 8},
    {4, 32},
    {4, 16},
    {4, 32},
    {4, 16},
    {2, 16},
}};

constexpr std::array<SectionType, kSectionTypeCount> kLengtheningOrder{
    SectionType::Solo,      SectionType::Chorus,    SectionType::Verse, SectionType::Bridge,
    SectionType::Breakdown, SectionType::PreChorus, SectionType::Outro, SectionType::Intro};

constexpr std::array<std::string_view, kSectionTypeCount> kSectionNames{"intro",  "verse", "prechorus", "chorus",
                                                                        "bridge", "solo",  "breakdown", "outro"};

constexpr double kSecondsPerMinute = 60.0;
constexpr int kAabaVersesPerPass = 3;
constexpr int kSecondChorus = 2;
constexpr int kFifthAbove = 7;
constexpr double kBeatEpsilon = 1.0e-6;

using Types = std::vector<SectionType>;

std::string lowerCase(std::string_view text)
{
    std::string result;
    result.reserve(text.size());
    for (const char character : text)
        result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
    return result;
}

std::size_t positionAfterChorus(const Types& types, int chorus) noexcept
{
    int seen = 0;
    for (std::size_t index = 0; index < types.size(); ++index)
        if (types[index] == SectionType::Chorus && ++seen == chorus)
            return index + 1;
    return types.size();
}

std::size_t positionOfLastChorus(const Types& types) noexcept
{
    for (std::size_t index = types.size(); index > 0; --index)
        if (types[index - 1] == SectionType::Chorus)
            return index - 1;
    return types.size();
}

int countOf(const Types& types, SectionType type) noexcept
{
    return static_cast<int>(std::count(types.begin(), types.end(), type));
}

void insertRepeated(Types& types, std::size_t position, SectionType type, int count)
{
    types.insert(types.begin() + static_cast<std::ptrdiff_t>(std::min(position, types.size())),
                 static_cast<std::size_t>(std::max(0, count)), type);
}

Types versesAndChoruses(const SongSettings& settings, bool withPreChorus)
{
    Types types;
    for (int verse = 1; verse <= settings.verses; ++verse)
    {
        types.push_back(SectionType::Verse);
        if (withPreChorus && settings.preChorus)
            types.push_back(SectionType::PreChorus);
        if (verse <= settings.choruses)
            types.push_back(SectionType::Chorus);
    }
    for (int chorus = settings.verses + 1; chorus <= settings.choruses; ++chorus)
        types.push_back(SectionType::Chorus);
    return types;
}

void insertSolosBeforeLastChorus(Types& types, int solos)
{
    insertRepeated(types, positionOfLastChorus(types), SectionType::Solo, solos);
}

void insertBreakdownAfterSecondChorus(Types& types, const SongSettings& settings)
{
    if (!settings.breakdown)
        return;
    const int chorus = std::min(kSecondChorus, countOf(types, SectionType::Chorus));
    insertRepeated(types, chorus > 0 ? positionAfterChorus(types, chorus) : types.size(), SectionType::Breakdown, 1);
}

Types verseChorusBody(const SongSettings& settings)
{
    auto types = versesAndChoruses(settings, true);
    insertBreakdownAfterSecondChorus(types, settings);
    insertSolosBeforeLastChorus(types, settings.solos);
    return types;
}

Types verseChorusBridgeBody(const SongSettings& settings)
{
    if (settings.bridges <= 0)
        return verseChorusBody(settings);

    auto types = versesAndChoruses(settings, true);
    const int choruses = countOf(types, SectionType::Chorus);
    const int firstAfter = std::min(kSecondChorus, choruses);
    std::size_t bridge = 0;
    if (firstAfter > 0)
        bridge = positionAfterChorus(types, firstAfter);
    else
        bridge = types.empty() ? 0 : types.size() - 1;
    insertRepeated(types, bridge, SectionType::Bridge, 1);
    insertRepeated(types, bridge + 1, SectionType::Solo, settings.solos);
    if (settings.breakdown)
        insertRepeated(types, bridge + 1 + static_cast<std::size_t>(std::max(0, settings.solos)),
                       SectionType::Breakdown, 1);

    if (settings.bridges > 1)
    {
        const int secondAfter = std::max(choruses - 1, firstAfter + 1);
        insertRepeated(types, secondAfter <= choruses ? positionAfterChorus(types, secondAfter) : types.size(),
                       SectionType::Bridge, 1);
    }
    return types;
}

Types aabaBody(const SongSettings& settings)
{
    Types types;
    const int passes = (settings.verses + kAabaVersesPerPass - 1) / kAabaVersesPerPass;
    for (int pass = 0; pass < passes; ++pass)
    {
        const bool soloPass = pass == passes - 1 && settings.solos > 0;
        types.push_back(SectionType::Verse);
        types.push_back(soloPass ? SectionType::Solo : SectionType::Verse);
        types.push_back(SectionType::Bridge);
        types.push_back(SectionType::Verse);
    }
    return types;
}

Types bluesBody(const SongSettings& settings)
{
    auto types = versesAndChoruses(settings, false);
    insertSolosBeforeLastChorus(types, settings.solos);
    return types;
}

Types customBody(const std::vector<std::string>& form)
{
    Types types;
    for (const auto& name : form)
        types.push_back(SongBuilder::typeOfName(name));
    return types;
}

Types bodyOf(const SongSettings& settings, const std::vector<std::string>& customForm)
{
    switch (settings.form)
    {
    case SongForm::VerseChorus:
        return verseChorusBody(settings);
    case SongForm::VerseChorusBridge:
        return verseChorusBridgeBody(settings);
    case SongForm::Aaba:
        return aabaBody(settings);
    case SongForm::TwelveBarBlues:
        return bluesBody(settings);
    case SongForm::Custom:
        break;
    }
    return customBody(customForm);
}

bool isTwelveBarSection(SectionType type, SongForm form) noexcept
{
    return form == SongForm::TwelveBarBlues &&
           (type == SectionType::Verse || type == SectionType::Chorus || type == SectionType::Solo);
}

std::vector<SongSection> sectionsOf(const Types& types, const std::vector<int>& bars)
{
    std::vector<SongSection> sections;
    std::array<int, kSectionTypeCount> repeats{};
    for (std::size_t index = 0; index < types.size(); ++index)
    {
        if (bars[index] <= 0 || static_cast<int>(sections.size()) >= kMaxSongSections)
            continue;
        auto& repeat = repeats[static_cast<std::size_t>(types[index])];
        sections.push_back(SongSection{types[index], static_cast<std::uint16_t>(bars[index]),
                                       static_cast<std::uint8_t>(repeat++), 0.0f, 0.0f, TransitionKind::None, 0});
    }
    return sections;
}

int adjustment(const SongSection& section, int wanted, SongForm form) noexcept
{
    if (isTwelveBarSection(section.type, form))
        return 0;
    const auto limits = SongBuilder::limitsOf(section.type);
    const int length = section.bars;
    if (wanted > 0)
        return std::max(0, std::min(wanted, limits.maximum - length));
    return std::min(0, std::max(wanted, limits.minimum - length));
}

bool fitPass(std::vector<SongSection>& sections, int& delta, SongForm form)
{
    bool changed = false;
    const int direction = delta > 0 ? 1 : -1;
    for (std::size_t order = 0; order < kLengtheningOrder.size(); ++order)
    {
        const auto type =
            direction > 0 ? kLengtheningOrder[order] : kLengtheningOrder[kLengtheningOrder.size() - 1 - order];
        for (auto& section : sections)
        {
            if (section.type != type || std::abs(delta) < SongBuilder::kFitStep)
                continue;
            const int step = adjustment(section, direction * SongBuilder::kFitStep, form);
            section.bars = static_cast<std::uint16_t>(section.bars + step);
            delta -= step;
            changed = changed || step != 0;
        }
    }
    return changed;
}

void trimToMaximumBars(std::vector<SongSection>& sections)
{
    int total = 0;
    std::vector<SongSection> kept;
    for (auto section : sections)
    {
        const int room = kMaxSongBars - total;
        if (room <= 0)
            break;
        section.bars = static_cast<std::uint16_t>(std::min<int>(section.bars, room));
        total += section.bars;
        kept.push_back(section);
    }
    sections = kept;
}

struct WrittenSection
{
    SectionType type;
    std::vector<ChordSlot> chords;
};

std::vector<ChordSlot> expandedChords(const ProgressionSource& source)
{
    const auto expanded = ProgressionScript::expand(source);
    if (expanded.error)
        return {};
    return {expanded.progression.slots.begin(), expanded.progression.slots.end()};
}

double beatsOf(const std::vector<ChordSlot>& chords) noexcept
{
    double beats = 0.0;
    for (const auto& slot : chords)
        beats += static_cast<double>(slot.lengthInBeats);
    return beats;
}

int barsOfBeats(double beats, const Meter& meter) noexcept
{
    return std::max(1, static_cast<int>(std::ceil(beats / meter.beatsPerBar() - kBeatEpsilon)));
}

std::vector<ChordSlot> transposedChords(std::vector<ChordSlot> chords, int semitones)
{
    for (auto& slot : chords)
    {
        slot.chord.root = static_cast<std::uint8_t>((slot.chord.root + semitones) % kPitchClasses);
        slot.chord.bass = static_cast<std::uint8_t>((slot.chord.bass + semitones) % kPitchClasses);
    }
    return chords;
}

std::vector<WrittenSection> writtenSections(const SongSettings& settings, std::string_view text)
{
    const auto parsed = ProgressionScript::parse(text);
    if (parsed.error)
        return {};
    const auto& source = parsed.source;
    const bool named = std::any_of(source.sections.begin(), source.sections.end(),
                                   [](const ScriptSection& section) { return !section.name.empty(); });
    if (!named)
    {
        const auto verse = expandedChords(source);
        if (verse.empty())
            return {};
        std::vector<WrittenSection> sections;
        sections.push_back({SectionType::Intro, {}});
        sections.push_back({SectionType::Verse, verse});
        if (settings.choruses > 0)
            sections.push_back({SectionType::Chorus, transposedChords(verse, kFifthAbove)});
        sections.push_back({SectionType::Outro, {}});
        return sections;
    }

    std::vector<std::string> order = source.form;
    if (order.empty())
        for (const auto& section : source.sections)
            order.push_back(section.name);

    std::vector<WrittenSection> sections;
    for (const auto& name : order)
    {
        const auto found = std::find_if(source.sections.begin(), source.sections.end(),
                                        [&name](const ScriptSection& section) { return section.name == name; });
        if (found == source.sections.end())
            continue;
        ProgressionSource single;
        single.sections.push_back(*found);
        sections.push_back({SongBuilder::typeOfName(name), expandedChords(single)});
    }
    return sections;
}

void appendChords(SongPlan& plan, const SectionChords& chords, std::size_t sectionIndex, int firstBar,
                  const Meter& meter)
{
    const double beatsPerBar = meter.beatsPerBar();
    double beat = 0.0;
    for (const auto& planned : chords)
    {
        const auto& slot = planned.slot;
        const double absolute = firstBar * beatsPerBar + beat;
        const auto bar = static_cast<int>(std::floor(absolute / beatsPerBar + kBeatEpsilon));
        const double inBar = std::max(0.0, absolute - bar * beatsPerBar);
        plan.chords.push_back(SongChord{slot.chord, static_cast<std::uint16_t>(bar), static_cast<float>(inBar),
                                        slot.lengthInBeats, static_cast<std::uint8_t>(sectionIndex), planned.key,
                                        {}, ChordTransition::Repeat, slot.scale});
        beat += static_cast<double>(slot.lengthInBeats);
    }
}

SectionChords inSectionKey(const std::vector<ChordSlot>& slots, SongKey key)
{
    SectionChords chords;
    chords.reserve(slots.size());
    for (const auto& slot : slots)
        chords.push_back(PlannedChord{slot, key});
    return chords;
}
}

SectionLimits SongBuilder::limitsOf(SectionType type) noexcept
{
    return kLimits[static_cast<std::size_t>(type)];
}

SectionType SongBuilder::typeOfName(std::string_view name) noexcept
{
    const auto lower = lowerCase(name);
    for (std::size_t index = 0; index < kSectionNames.size(); ++index)
        if (lower == kSectionNames[index])
            return static_cast<SectionType>(index);
    if (lower == "b")
        return SectionType::Chorus;
    if (lower == "c")
        return SectionType::Bridge;
    return SectionType::Verse;
}

int SongBuilder::barsOfSeconds(double seconds, double bpm, const Meter& meter) noexcept
{
    return static_cast<int>(std::lround(seconds * bpm / (kSecondsPerMinute * meter.beatsPerBar())));
}

int SongBuilder::targetBars(const SongSettings& settings, double bpm, const Meter& meter) noexcept
{
    if (settings.lengthUnit == SongLengthUnit::Bars)
        return settings.barsTarget;
    return barsOfSeconds(static_cast<double>(settings.seconds), bpm, meter);
}

std::vector<SongSection> SongBuilder::sequence(const SongSettings& settings, const std::vector<std::string>& customForm)
{
    Types types{SectionType::Intro};
    const auto body = bodyOf(settings, customForm);
    types.insert(types.end(), body.begin(), body.end());
    types.push_back(SectionType::Outro);

    std::vector<int> bars;
    for (const auto type : types)
        bars.push_back(isTwelveBarSection(type, settings.form) ? kBluesChorusBars : sectionBars(settings, type));
    return sectionsOf(types, bars);
}

int SongBuilder::totalBars(const std::vector<SongSection>& sections) noexcept
{
    int total = 0;
    for (const auto& section : sections)
        total += section.bars;
    return total;
}

FitStatus SongBuilder::fit(std::vector<SongSection>& sections, int target, SongForm form)
{
    int delta = target - totalBars(sections);
    while (std::abs(delta) >= kFitStep)
        if (!fitPass(sections, delta, form))
            break;

    if (std::abs(delta) == 1)
        for (auto& section : sections)
            if (section.type == SectionType::Outro && delta != 0)
            {
                const int step = adjustment(section, delta, form);
                section.bars = static_cast<std::uint16_t>(section.bars + step);
                delta -= step;
            }

    return std::abs(delta) <= 1 ? FitStatus::Fitted : FitStatus::Unreachable;
}

void SongBuilder::build(const SongInputs& inputs, SongPlan& plan)
{
    const auto& settings = inputs.settings;
    plan.sections.clear();
    plan.chords.clear();
    plan.key = settings.key;
    plan.end = settings.end;
    plan.blues = settings.style == ImprovStyle::Blues;
    plan.meter = inputs.meter;

    std::vector<SongSection> sections;
    std::vector<std::vector<ChordSlot>> written;
    if (settings.source == SongSource::MyProgression)
    {
        Types types;
        std::vector<int> bars;
        for (auto& section : writtenSections(settings, inputs.progression))
        {
            types.push_back(section.type);
            const bool generated = section.chords.empty();
            bars.push_back(generated ? sectionBars(settings, section.type)
                                     : barsOfBeats(beatsOf(section.chords), inputs.meter));
            if (bars.back() > 0)
                written.push_back(std::move(section.chords));
        }
        sections = sectionsOf(types, bars);
    }
    else
    {
        const auto parsed = ProgressionScript::parse(inputs.progression);
        sections = sequence(settings, parsed.error ? std::vector<std::string>{} : parsed.source.form);
    }

    const int target = targetBars(settings, inputs.bpm, inputs.meter);
    plan.targetBars = static_cast<std::uint16_t>(std::clamp(target, 0, kMaxSongBars));
    plan.fitStatus = settings.fit ? fit(sections, target, settings.form) : FitStatus::Exact;
    trimToMaximumBars(sections);
    SectionProfile::assignIntensities(sections);
    TransitionPlanner::assign(sections);
    if (inputs.modulation)
        HarmonyPlanner::assignKeyShifts(sections, settings);

    std::array<int, kSectionTypeCount> typeCounts{};
    for (const auto& section : sections)
        ++typeCounts[static_cast<std::size_t>(section.type)];

    std::vector<SectionChords> sectionChords;
    for (std::size_t index = 0; index < sections.size(); ++index)
    {
        const auto& section = sections[index];
        const SongKey key = HarmonyPlanner::sectionKey(settings.key, section);
        const double beats = static_cast<double>(section.bars) * inputs.meter.beatsPerBar();
        std::vector<ChordSlot> chords;
        if (settings.source == SongSource::MyProgression && index < written.size() && !written[index].empty())
        {
            chords = SongTemplates::fillBeats(transposedChords(written[index], section.keyShift), beats);
        }
        else
        {
            const int variant = SongTemplates::pick(settings.style, section.type, section.repeatIndex, settings.seed,
                                                    typeCounts[static_cast<std::size_t>(section.type)]);
            chords =
                SongTemplates::sectionChords(settings.style, section.type, variant, key, section.bars, inputs.meter);
        }
        sectionChords.push_back(inSectionKey(chords, key));
    }
    HarmonyPlanner::applyCadences(sections, sectionChords, settings.end, plan.blues, inputs.meter.beatsPerBar());

    int firstBar = 0;
    for (std::size_t index = 0; index < sections.size(); ++index)
    {
        plan.sections.push_back(sections[index]);
        appendChords(plan, sectionChords[index], index, firstBar, inputs.meter);
        firstBar += sections[index].bars;
    }
    plan.totalBars = static_cast<std::uint16_t>(firstBar);
    HarmonyPlanner::annotate(plan);
    SongConductor::index(plan);
}
}
