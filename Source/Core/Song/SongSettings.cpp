#include "Core/Song/SongSettings.h"

namespace arpe
{
namespace
{
int presentWhen(bool condition) noexcept
{
    return condition ? 1 : 0;
}

int whenLong(int count, int bars) noexcept
{
    return bars > 0 ? count : 0;
}
}

int sectionCount(const SongSettings& settings, SectionType type) noexcept
{
    switch (type)
    {
    case SectionType::Intro:
        return presentWhen(settings.introBars > 0);
    case SectionType::Verse:
        return whenLong(settings.verses, settings.verseBars);
    case SectionType::PreChorus:
        return settings.preChorus ? whenLong(settings.verses, settings.preChorusBars) : 0;
    case SectionType::Chorus:
        return whenLong(settings.choruses, settings.chorusBars);
    case SectionType::Bridge:
        return whenLong(settings.bridges, settings.bridgeBars);
    case SectionType::Solo:
        return whenLong(settings.solos, settings.soloBars);
    case SectionType::Breakdown:
        return presentWhen(settings.breakdown && settings.breakdownBars > 0);
    case SectionType::Outro:
        break;
    }
    return presentWhen(settings.outroBars > 0);
}

int sectionBars(const SongSettings& settings, SectionType type) noexcept
{
    switch (type)
    {
    case SectionType::Intro:
        return settings.introBars;
    case SectionType::Verse:
        return settings.verseBars;
    case SectionType::PreChorus:
        return settings.preChorusBars;
    case SectionType::Chorus:
        return settings.chorusBars;
    case SectionType::Bridge:
        return settings.bridgeBars;
    case SectionType::Solo:
        return settings.soloBars;
    case SectionType::Breakdown:
        return settings.breakdownBars;
    case SectionType::Outro:
        break;
    }
    return settings.outroBars;
}
}
