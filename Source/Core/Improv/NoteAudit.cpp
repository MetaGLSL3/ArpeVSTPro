#include "Core/Improv/NoteAudit.h"

#include <vector>

namespace arpe
{
AuditReport NoteAudit::run(const AuditNote* notes, std::size_t count, const AnalyzedProgression& source,
                           const SoundingNote* others, std::size_t otherCount, const AuditSettings& settings)
{
    SafetyContext context;
    context.source = &source;
    context.style = settings.style;
    context.safety = settings.level == ImprovSafety::Free ? ImprovSafety::Strict : settings.level;
    context.low = settings.low;
    context.high = settings.high;
    context.meter = settings.meter;
    context.others = others;
    context.otherCount = otherCount;

    std::vector<PlannedNote> planned(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        planned[index].ppq = notes[index].ppq;
        planned[index].length = static_cast<float>(notes[index].length);
        planned[index].note = static_cast<std::uint8_t>(notes[index].pitch);
    }

    AuditReport report;
    report.total = static_cast<int>(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        const WrongNote kind = NoteSafetyGuard::classify(context, planned.data(), count, index);
        if (kind == WrongNote::None)
            continue;
        ++report.wrongNotes[static_cast<std::size_t>(kind) - 1];
        if (kind == WrongNote::Chromatic && context.safety == ImprovSafety::ResolvedChromatic)
            ++report.unresolvedChromatic;
    }
    return report;
}
}
