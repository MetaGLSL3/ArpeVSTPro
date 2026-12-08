#pragma once

#include <catch2/catch_test_macros.hpp>

#include <charconv>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <vector>

#include "Core/Theory/ChordParser.h"
#include "Core/Theory/KeyAnalyzer.h"
#include "Core/Theory/Meter.h"

namespace arpe::testing
{
struct CorpusEntry
{
    std::string name;
    std::string progressionText;
    std::string key;
    std::string mode;
    std::string chordFunctions;
    std::string styleContexts;
    std::string form;
    std::vector<int> cadenceBars;
    arpe::Meter meter;
    std::unique_ptr<arpe::AnalyzedProgression> data;
};

inline std::vector<std::string> split(std::string_view text, char separator)
{
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const auto end = text.find(separator, start);
        fields.emplace_back(text.substr(start, end == std::string_view::npos ? text.size() - start : end - start));
        if (end == std::string_view::npos)
            break;
        start = end + 1;
    }
    return fields;
}

inline int parsePositiveInteger(std::string_view text)
{
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    REQUIRE(error == std::errc{});
    REQUIRE(end == text.data() + text.size());
    REQUIRE(value > 0);
    return value;
}

inline std::vector<int> parseCadenceBars(std::string_view text)
{
    std::vector<int> bars;
    for (const auto& field : split(text, ','))
        bars.push_back(parsePositiveInteger(field));
    return bars;
}

inline std::vector<CorpusEntry> loadCorpus()
{
    std::vector<CorpusEntry> entries;
    std::unordered_map<std::string, std::vector<std::string>> metadataByName;
    std::ifstream metadataFile{ARPE_IMPROV_METADATA};
    REQUIRE(metadataFile.is_open());
    std::string line;
    while (std::getline(metadataFile, line))
    {
        const auto fields = split(line, '|');
        REQUIRE(fields.size() == 8);
        REQUIRE_FALSE(fields[0].empty());
        REQUIRE_FALSE(fields[1].empty());
        REQUIRE_FALSE(fields[2].empty());
        REQUIRE_FALSE(fields[3].empty());
        REQUIRE_FALSE(fields[4].empty());
        REQUIRE_FALSE(fields[6].empty());
        const auto [iterator, inserted] = metadataByName.emplace(fields[0], fields);
        REQUIRE(inserted);
        static_cast<void>(iterator);
    }

    std::ifstream file{ARPE_IMPROV_CORPUS};
    REQUIRE(file.is_open());
    while (std::getline(file, line))
    {
        const auto separator = line.find('|');
        if (separator == std::string::npos)
            continue;
        const std::string name = line.substr(0, separator);
        const auto metadata = metadataByName.find(name);
        INFO("metadata for " << name);
        REQUIRE(metadata != metadataByName.end());
        const auto& fields = metadata->second;
        const auto meterParts = split(fields[5], '/');
        REQUIRE(meterParts.size() == 2);
        const auto meter = arpe::Meter::fromTimeSignature(parsePositiveInteger(meterParts[0]),
                                                          parsePositiveInteger(meterParts[1]));
        REQUIRE(meter.has_value());

        const std::string progressionText = line.substr(separator + 1);
        const auto parsed = arpe::ChordParser::parseProgression(progressionText);
        INFO("progression " << line);
        REQUIRE_FALSE(parsed.error.has_value());
        CorpusEntry entry;
        entry.name = name;
        entry.progressionText = progressionText;
        entry.key = fields[1];
        entry.mode = fields[2];
        entry.chordFunctions = fields[3];
        entry.styleContexts = fields[4];
        entry.form = fields[6];
        entry.cadenceBars = parseCadenceBars(fields[7]);
        entry.meter = *meter;
        entry.data = std::make_unique<arpe::AnalyzedProgression>();
        entry.data->progression = parsed.progression;
        entry.data->progression.revision = 1;
        entry.data->analysis = arpe::KeyAnalyzer::analyze(entry.data->progression);
        entries.push_back(std::move(entry));
        metadataByName.erase(metadata);
    }
    REQUIRE(metadataByName.empty());
    return entries;
}
}
