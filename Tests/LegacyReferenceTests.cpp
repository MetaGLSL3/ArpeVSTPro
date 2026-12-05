#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <juce_events/juce_events.h>

#include "FactoryPresets.h"
#include "Plugin/StateMigration.h"
#include "Plugin/StateSerializer.h"
#include "PluginRig.h"

namespace
{
constexpr int kLegacyBarsRecorded = 16;
constexpr int kReleaseTwoBarsRecorded = 8;
constexpr double kBeatsPerBar = 4.0;
constexpr double kSecondsPerMinute = 60.0;
constexpr int kBytesPerEvent = 8;
constexpr int kBitsPerByte = 8;
constexpr int kUnsignedBytes = 4;
constexpr int kSchemaTwo = 2;
constexpr const char* kRecordVariable = "ARPE_RECORD_LEGACY";

using Bytes = std::vector<std::uint8_t>;

void appendUnsigned(Bytes& bytes, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += kBitsPerByte)
        bytes.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
}

std::uint32_t readUnsigned(const Bytes& bytes, std::size_t offset)
{
    std::uint32_t value = 0;
    for (int index = 0; index < kUnsignedBytes; ++index)
        value |= static_cast<std::uint32_t>(bytes[offset + static_cast<std::size_t>(index)]) << (index * kBitsPerByte);
    return value;
}

void appendPresetOutput(Bytes& bytes, const juce::File& file, int bars)
{
    arpetest::PluginRig rig;
    REQUIRE(rig.processor->loadPreset(file));
    rig.set(arpetest::Ids::hostSync, 0.0f);
    rig.set(arpetest::Ids::play, 1.0f);

    const double bpm = rig.processor->parameters().getRawParameterValue(arpetest::Ids::bpm)->load();
    rig.runSeconds(bars * kBeatsPerBar * kSecondsPerMinute / bpm);

    appendUnsigned(bytes, static_cast<std::uint32_t>(rig.events.size()));
    for (const auto& event : rig.events)
    {
        appendUnsigned(bytes, static_cast<std::uint32_t>(event.sample));
        bytes.push_back(event.isNoteOn ? 1 : 0);
        bytes.push_back(static_cast<std::uint8_t>(event.channel));
        bytes.push_back(static_cast<std::uint8_t>(event.note));
        bytes.push_back(static_cast<std::uint8_t>(event.velocity));
    }
}

Bytes renderLegacyPresets()
{
    Bytes bytes;
    int legacyCount = 0;
    for (const auto& file : arpetest::factoryPresetFiles())
    {
        if (!arpetest::isLegacyPreset(file))
            continue;
        ++legacyCount;
        appendPresetOutput(bytes, file, kLegacyBarsRecorded);
    }
    REQUIRE(legacyCount == arpetest::legacyPresetNames().size());
    return bytes;
}

bool isSchemaTwoPreset(const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse(file);
    return xml != nullptr && xml->getIntAttribute("schema") == kSchemaTwo;
}

Bytes renderReleaseTwoPresets()
{
    Bytes bytes;
    int count = 0;
    for (const auto& file : arpetest::factoryPresetFiles())
    {
        if (!isSchemaTwoPreset(file))
            continue;
        ++count;
        appendPresetOutput(bytes, file, kReleaseTwoBarsRecorded);
    }
    REQUIRE(count == arpetest::factoryPresetFiles().size());
    return bytes;
}

struct Reference
{
    Bytes legacy;
    Bytes releaseTwo;
};

Reference loadReference()
{
    const juce::File file{ARPE_LEGACY_REFERENCE};
    REQUIRE(file.existsAsFile());
    juce::MemoryBlock block;
    REQUIRE(file.loadFileAsData(block));
    const auto* data = static_cast<const std::uint8_t*>(block.getData());
    const Bytes bytes(data, data + block.getSize());
    REQUIRE(bytes.size() > kUnsignedBytes);
    const auto legacySize = readUnsigned(bytes, 0);
    const auto legacyStart = static_cast<std::ptrdiff_t>(kUnsignedBytes);
    const auto legacyEnd = legacyStart + static_cast<std::ptrdiff_t>(legacySize);
    REQUIRE(static_cast<std::size_t>(legacyEnd) <= bytes.size());
    return {Bytes(bytes.begin() + legacyStart, bytes.begin() + legacyEnd),
            Bytes(bytes.begin() + legacyEnd, bytes.end())};
}

void writeReference(const juce::File& destination, const Reference& reference)
{
    Bytes bytes;
    appendUnsigned(bytes, static_cast<std::uint32_t>(reference.legacy.size()));
    bytes.insert(bytes.end(), reference.legacy.begin(), reference.legacy.end());
    bytes.insert(bytes.end(), reference.releaseTwo.begin(), reference.releaseTwo.end());
    REQUIRE(destination.replaceWithData(bytes.data(), bytes.size()));
}

const char* recordTarget()
{
    return std::getenv(kRecordVariable);
}

void compare(const Bytes& expected, const Bytes& rendered)
{
    REQUIRE(rendered.size() > kBytesPerEvent);
    REQUIRE(expected.size() == rendered.size());
    CHECK(std::memcmp(expected.data(), rendered.data(), rendered.size()) == 0);
}
}

TEST_CASE("factory presets reproduce the recorded 1.x voices and arp output", "[legacy][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto rendered = renderLegacyPresets();
    if (const char* target = recordTarget())
    {
        auto reference = loadReference();
        reference.legacy = rendered;
        writeReference(juce::File{juce::String::fromUTF8(target)}, reference);
        return;
    }
    compare(loadReference().legacy, rendered);
}

TEST_CASE("schema 2 factory presets reproduce the recorded 2.0.0 output of every part", "[legacy][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto rendered = renderReleaseTwoPresets();
    if (const char* target = recordTarget())
    {
        auto reference = loadReference();
        reference.releaseTwo = rendered;
        writeReference(juce::File{juce::String::fromUTF8(target)}, reference);
        return;
    }
    compare(loadReference().releaseTwo, rendered);
}
