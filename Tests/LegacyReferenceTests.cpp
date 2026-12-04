#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <juce_events/juce_events.h>

#include "FactoryPresets.h"
#include "Plugin/StateSerializer.h"
#include "PluginRig.h"

namespace
{
constexpr int kBarsRecorded = 16;
constexpr double kBeatsPerBar = 4.0;
constexpr double kSecondsPerMinute = 60.0;
constexpr int kBytesPerEvent = 8;
constexpr int kBitsPerByte = 8;
constexpr const char* kRecordVariable = "ARPE_RECORD_LEGACY";

void appendUnsigned(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += kBitsPerByte)
        bytes.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
}

std::vector<std::uint8_t> renderFactoryPresets()
{
    std::vector<std::uint8_t> bytes;
    int legacyCount = 0;
    for (const auto& file : arpetest::factoryPresetFiles())
    {
        if (!arpetest::isLegacyPreset(file))
            continue;
        ++legacyCount;
        arpetest::PluginRig rig;
        REQUIRE(rig.processor->loadPreset(file));
        rig.set(arpetest::Ids::hostSync, 0.0f);
        rig.set(arpetest::Ids::play, 1.0f);

        const double bpm = rig.processor->parameters().getRawParameterValue(arpetest::Ids::bpm)->load();
        rig.runSeconds(kBarsRecorded * kBeatsPerBar * kSecondsPerMinute / bpm);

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
    REQUIRE(legacyCount == arpetest::legacyPresetNames().size());
    return bytes;
}
}

TEST_CASE("factory presets reproduce the recorded 1.x voices and arp output", "[legacy][state]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto rendered = renderFactoryPresets();
    REQUIRE(rendered.size() > kBytesPerEvent);

    const juce::File reference{ARPE_LEGACY_REFERENCE};
    if (const char* target = std::getenv(kRecordVariable))
    {
        const juce::File destination{juce::String::fromUTF8(target)};
        REQUIRE(destination.replaceWithData(rendered.data(), rendered.size()));
        return;
    }

    REQUIRE(reference.existsAsFile());
    juce::MemoryBlock expected;
    REQUIRE(reference.loadFileAsData(expected));
    REQUIRE(expected.getSize() == rendered.size());
    CHECK(std::memcmp(expected.getData(), rendered.data(), rendered.size()) == 0);
}
