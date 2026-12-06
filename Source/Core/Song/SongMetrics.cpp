#include "Core/Song/SongMetrics.h"

#include <cmath>

#include "Core/Song/SongConductor.h"
#include "Core/Theory/Note.h"

namespace arpe
{
SongMetricReport SongMetrics::analyse(const SongPlan& plan) noexcept
{
    SongMetricReport report;
    if (plan.sections.size() == 0 || plan.totalBars == 0)
    {
        report.structure = false;
        report.firstFailureBar = 0;
        return report;
    }

    int firstBar = 0;
    for (const SongSection& section : plan.sections)
    {
        if (section.bars == 0)
        {
            report.structure = false;
            report.firstFailureBar = firstBar;
        }
        firstBar += section.bars;
    }
    if (firstBar != plan.totalBars)
    {
        report.structure = false;
        report.firstFailureBar = firstBar;
    }

    if (plan.chords.size() == 0)
    {
        report.harmony = false;
        report.firstFailureBar = 0;
    }
    else
    {
        const Chord& last = plan.chords[plan.chords.size() - 1].chord;
        if (pitchClassOf(last.root) != pitchClassOf(plan.key.root))
        {
            report.harmony = false;
            report.firstFailureBar = plan.totalBars - 1;
        }
    }

    for (int bar = 0; bar < plan.totalBars; ++bar)
    {
        const BarContext context = SongConductor::contextFor(plan, bar);
        if (!context.active)
        {
            report.sync = false;
            if (report.firstFailureBar < 0)
                report.firstFailureBar = bar;
        }
    }

    if (plan.end == SongEnd::Loop && plan.totalBars < 1)
        report.introOutro = false;
    return report;
}
}
