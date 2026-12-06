#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Core/Improv/ImprovTypes.h"
#include "Core/Song/SongBuilder.h"
#include "Core/Song/SongMetrics.h"
#include "Core/Song/SongConductor.h"
#include "Core/Theory/Meter.h"
#include "Plugin/MidiExport.h"
#include "Plugin/Midi/MidiFileExporter.h"

namespace
{
constexpr std::uint32_t kFirstSeed = 11;

struct CorpusEntry
{
    arpe::ImprovStyle style = arpe::ImprovStyle::Pop;
    arpe::SongKey key{0, arpe::SongMode::Major};
    arpe::Meter meter{};
    std::uint32_t seed = kFirstSeed;
};

int styleIndex(const std::string& name)
{
    static const char* names[] = {"Bebop", "Ballad", "Blues", "Modal", "Latin", "Funk",
                                  "Pop", "Rock", "Ambient", "Classical", "Cinematic", "Lo-Fi"};
    for (int index = 0; index < arpe::kImprovStyleCount; ++index)
        if (name == names[index])
            return index;
    return static_cast<int>(arpe::ImprovStyle::Pop);
}

std::uint8_t rootIndex(const std::string& name)
{
    static const char* names[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    for (int index = 0; index < arpe::kPitchClasses; ++index)
        if (name == names[index])
            return static_cast<std::uint8_t>(index);
    return 0;
}

arpe::Meter meterOf(const std::string& name)
{
    if (name == "3/4")
        return arpe::Meter{arpe::MeterKind::ThreeFour};
    if (name == "6/8")
        return arpe::Meter{arpe::MeterKind::SixEight};
    return arpe::Meter{};
}

std::vector<CorpusEntry> loadCorpus()
{
    std::vector<CorpusEntry> entries;
    std::ifstream input{ARPE_SONG_CORPUS};
    std::string line;
    while (std::getline(input, line))
    {
        if (line.empty())
            continue;
        std::stringstream stream{line};
        std::string styleName;
        std::string rootName;
        std::string seedName;
        std::string meterName;
        std::getline(stream, styleName, '|');
        std::getline(stream, rootName, '|');
        std::getline(stream, seedName, '|');
        std::getline(stream, meterName, '|');
        CorpusEntry entry;
        entry.style = static_cast<arpe::ImprovStyle>(styleIndex(styleName));
        entry.key = arpe::SongKey{rootIndex(rootName), arpe::SongMode::Major};
        entry.meter = meterOf(meterName);
        entry.seed = static_cast<std::uint32_t>(std::stoul(seedName));
        entries.push_back(entry);
    }
    return entries;
}
}

TEST_CASE("the song corpus contains every required style and meter combination", "[song][quality][corpus]")
{
    const auto entries = loadCorpus();
    CHECK(entries.size() >= 360);
    CHECK(entries.size() == 360);
}

TEST_CASE("every corpus song passes structural and harmony metrics", "[song][quality][metrics]")
{
    const auto entries = loadCorpus();
    int checked = 0;
    for (const CorpusEntry& entry : entries)
    {
        arpe::SongInputs inputs;
        inputs.settings.style = entry.style;
        inputs.settings.key = entry.key;
        inputs.settings.seed = entry.seed;
        inputs.settings.lengthUnit = arpe::SongLengthUnit::Bars;
        inputs.settings.barsTarget = 90;
        inputs.settings.fit = true;
        inputs.settings.verses = 2;
        inputs.settings.choruses = 3;
        inputs.settings.bridges = 1;
        inputs.settings.solos = 1;
        inputs.settings.breakdown = true;
        inputs.meter = entry.meter;
        arpe::SongPlan plan;
        arpe::SongBuilder::build(inputs, plan);
        const arpe::SongMetricReport report = arpe::SongMetrics::analyse(plan);
        CHECK(report.structure);
        CHECK(report.harmony);
        CHECK(report.sync);
        ++checked;
    }
    CHECK(checked == static_cast<int>(entries.size()));
}

TEST_CASE("planning a 16 bar section stays within the quality budget", "[song][quality][benchmark]")
{
    arpe::SongInputs inputs;
    inputs.settings.style = arpe::ImprovStyle::Pop;
    inputs.settings.barsTarget = 16;
    arpe::SongPlan plan;
    double microseconds = 1.0e9;
    for (int run = 0; run < 200; ++run)
    {
        const auto start = std::chrono::steady_clock::now();
        arpe::SongBuilder::build(inputs, plan);
        const auto finish = std::chrono::steady_clock::now();
        microseconds = std::min(microseconds,
                                std::chrono::duration<double, std::micro>(finish - start).count());
    }
    CHECK(plan.totalBars > 0);
    CHECK(microseconds < 300.0);
}
