#pragma once

#include <array>
#include <cstddef>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe
{
struct AuditNote
{
    double ppq = 0.0;
    double length = 0.0;
    int pitch = 60;
};

struct AuditSettings
{
    ImprovStyle style = ImprovStyle::Bebop;
    ImprovSafety level = ImprovSafety::Strict;
    int low = 0;
    int high = 127;
    Meter meter{};
};

struct AuditReport
{
    std::array<int, kWrongNoteKinds> wrongNotes{};
    int total = 0;
    int repairs = 0;
    int restsInserted = 0;
    int unresolvedChromatic = 0;

    int count(WrongNote kind) const noexcept { return wrongNotes[static_cast<std::size_t>(kind) - 1]; }
};

class NoteAudit
{
public:
    static AuditReport run(const AuditNote* notes, std::size_t count, const AnalyzedProgression& source,
                           const SoundingNote* others, std::size_t otherCount, const AuditSettings& settings);
};
}
