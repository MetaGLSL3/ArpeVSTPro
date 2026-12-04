#pragma once

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Core/Improv/PhrasePlanner.h"
#include "Core/Theory/ChordFunction.h"
#include "Core/Theory/ChordParser.h"

namespace arpetest
{
inline const std::vector<std::string>& corpusProgressions()
{
    static const std::vector<std::string> progressions{
        "Dm7 G7 Cmaj7 A7b9",
        "Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7alt Gm6:8",
        "Cmaj7 Am7 Dm7 G7",
        "Am F C G",
        "C7 F7 C7 C7 F7 F7 C7 C7 G7 F7 C7 G7",
        "Fmaj7#11 Em7 Dm7 Cmaj7",
    };
    return progressions;
}

inline const std::vector<std::string>& diatonicProgressions()
{
    static const std::vector<std::string> progressions{"Cmaj7 Am7 Dm7 G7", "Am F C G", "C Am F G"};
    return progressions;
}

struct Package
{
    explicit Package(const std::string& text)
    {
        const auto parsed = arpe::ChordParser::parseProgression(text);
        REQUIRE_FALSE(parsed.error.has_value());
        data = std::make_unique<arpe::AnalyzedProgression>();
        data->progression = parsed.progression;
        data->progression.revision = 1;
        data->analysis = arpe::KeyAnalyzer::analyze(data->progression);
    }

    arpe::PhraseRequest request(arpe::ImprovStyle style = arpe::ImprovStyle::Bebop) const
    {
        arpe::PhraseRequest result;
        result.source = data.get();
        result.style = arpe::styleProfile(style);
        result.settings.style = style;
        result.settings.rest = 0.25f;
        result.settings.phraseBars = 2;
        result.settings.density = 0.55f;
        result.settings.seed = 4242;
        result.settings.low = 60;
        result.settings.high = 96;
        result.settings.motif = 0.0f;
        return result;
    }

    const arpe::Chord& chordAt(double ppq) const
    {
        const auto span = arpe::ProgressionTimeline::at(data->progression, ppq);
        return data->progression.slots[static_cast<std::size_t>(span.index)].chord;
    }

    arpe::PitchClassClasses classesAt(double ppq, bool blueStyle = false) const
    {
        const auto span = arpe::ProgressionTimeline::at(data->progression, ppq);
        const auto index = static_cast<std::size_t>(span.index);
        const auto& chord = data->progression.slots[index].chord;
        const auto& function = data->analysis.functions[index];
        const arpe::Chord* target =
            function.resolvesTo >= 0 ? &data->progression.slots[static_cast<std::size_t>(function.resolvesTo)].chord
                                     : nullptr;
        auto scale = arpe::ChordScaleSelector::select(chord, function, data->analysis.keys[index], target);
        if (blueStyle && (arpe::isDominantType(chord.quality) || arpe::isMinorType(chord.quality)))
            scale.blueNotes = true;
        return arpe::ChordScaleSelector::classify(chord, scale);
    }

    std::unique_ptr<arpe::AnalyzedProgression> data;
};

inline std::vector<arpe::PhrasePlan> planBars(const arpe::PhraseRequest& request, int bars)
{
    std::vector<arpe::PhrasePlan> plans;
    std::int64_t bar = 0;
    while (bar < bars)
    {
        const auto slot = arpe::PhrasePlanner::slotAt(request.settings, bar);
        arpe::PhrasePlan plan;
        arpe::PhrasePlanner::plan(request, slot, plan);
        plans.push_back(plan);
        bar = slot.nextStartBar;
    }
    return plans;
}

struct LineStats
{
    int notes = 0;
    int strongNotes = 0;
    int strongChordTones = 0;
    int chromatic = 0;
    int unresolved = 0;
    int leaps = 0;
    int recovered = 0;
    int intervals = 0;
    int widerThanFive = 0;
    int widerThanSeven = 0;
    int eighthOnsets = 0;
    int sixteenthOnsets = 0;
    int ghosts = 0;
    int lineNotes = 0;
    int blueOnDominants = 0;
    int dominantNotes = 0;
    int outOfKey = 0;
    double lengthSum = 0.0;
    int maxPhraseRange = 0;
    int onsetsInBars = 0;
};

inline LineStats measure(const Package& package, const arpe::PhraseRequest& request, int bars, bool blueStyle = false)
{
    LineStats stats;
    const arpe::Meter meter = request.settings.meter;
    for (const auto& plan : planBars(request, bars))
    {
        int low = 127;
        int high = 0;
        for (std::size_t index = 0; index < plan.notes.size(); ++index)
        {
            const auto& note = plan.notes[index];
            const auto classes = package.classesAt(note.ppq, blueStyle);
            const auto noteClass = arpe::ChordScaleSelector::classOf(classes, note.note);
            ++stats.notes;
            stats.lengthSum += note.length;
            stats.ghosts += note.ghost ? 1 : 0;
            stats.lineNotes += note.line ? 1 : 0;
            low = std::min<int>(low, note.note);
            high = std::max<int>(high, note.note);

            const double eighths = std::fmod(note.ppq * 2.0 + 1000.0, 1.0);
            const double sixteenths = std::fmod(note.ppq * 4.0 + 1000.0, 1.0);
            if (std::abs(eighths) < 1.0e-6 || std::abs(eighths - 1.0) < 1.0e-6)
                ++stats.eighthOnsets;
            const bool onSixteenth = std::abs(sixteenths) < 1.0e-6 || std::abs(sixteenths - 1.0) < 1.0e-6;
            const bool onEighth = std::abs(eighths) < 1.0e-6 || std::abs(eighths - 1.0) < 1.0e-6;
            if (onSixteenth && !onEighth)
                ++stats.sixteenthOnsets;

            if (meter.metricWeight(note.ppq) >= 0.8 - 1.0e-6)
            {
                ++stats.strongNotes;
                stats.strongChordTones +=
                    noteClass == arpe::NoteClass::ChordTone || noteClass == arpe::NoteClass::GuideTone ? 1 : 0;
            }

            const auto& chord = package.chordAt(note.ppq);
            if (arpe::isDominantType(chord.quality))
            {
                ++stats.dominantNotes;
                stats.blueOnDominants += noteClass == arpe::NoteClass::Blue ? 1 : 0;
            }

            const auto span = arpe::ProgressionTimeline::at(package.data->progression, note.ppq);
            const auto key = package.data->analysis.keys[static_cast<std::size_t>(span.index)];
            stats.outOfKey += (arpe::keyScaleMask(key) >> (note.note % 12) & 1u) == 0 ? 1 : 0;

            if (noteClass == arpe::NoteClass::Chromatic && !note.finalNote)
            {
                ++stats.chromatic;
                const bool resolved = index + 1 < plan.notes.size() &&
                                      std::abs(static_cast<int>(plan.notes[index + 1].note) - note.note) == 1;
                stats.unresolved += resolved ? 0 : 1;
            }

            if (index > 0)
            {
                const int move = static_cast<int>(note.note) - static_cast<int>(plan.notes[index - 1].note);
                const int size = std::abs(move);
                ++stats.intervals;
                stats.widerThanFive += size > 5 ? 1 : 0;
                stats.widerThanSeven += size > 7 ? 1 : 0;
                if (size > 5 && note.line && index + 1 < plan.notes.size() && plan.notes[index + 1].line)
                {
                    ++stats.leaps;
                    const int next = static_cast<int>(plan.notes[index + 1].note) - note.note;
                    const bool opposite = (next > 0) != (move > 0) && std::abs(next) >= 1 && std::abs(next) <= 2;
                    stats.recovered += opposite ? 1 : 0;
                }
            }
        }
        if (plan.notes.size() > 0)
            stats.maxPhraseRange = std::max(stats.maxPhraseRange, high - low);
    }
    stats.onsetsInBars = bars;
    return stats;
}

inline LineStats& operator+=(LineStats& total, const LineStats& add)
{
    total.notes += add.notes;
    total.strongNotes += add.strongNotes;
    total.strongChordTones += add.strongChordTones;
    total.chromatic += add.chromatic;
    total.unresolved += add.unresolved;
    total.leaps += add.leaps;
    total.recovered += add.recovered;
    total.intervals += add.intervals;
    total.widerThanFive += add.widerThanFive;
    total.widerThanSeven += add.widerThanSeven;
    total.eighthOnsets += add.eighthOnsets;
    total.sixteenthOnsets += add.sixteenthOnsets;
    total.ghosts += add.ghosts;
    total.lineNotes += add.lineNotes;
    total.blueOnDominants += add.blueOnDominants;
    total.dominantNotes += add.dominantNotes;
    total.outOfKey += add.outOfKey;
    total.lengthSum += add.lengthSum;
    total.maxPhraseRange = std::max(total.maxPhraseRange, add.maxPhraseRange);
    total.onsetsInBars += add.onsetsInBars;
    return total;
}

inline LineStats corpusStats(arpe::ImprovStyle style, const std::vector<std::string>& progressions, int bars = 192,
                             bool blueStyle = false)
{
    LineStats total;
    for (const auto& text : progressions)
    {
        const Package package{text};
        auto request = package.request(style);
        for (std::uint64_t seed = 1; seed <= 3; ++seed)
        {
            request.settings.seed = seed;
            total += measure(package, request, bars, blueStyle);
        }
    }
    return total;
}
}
