#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

#include "Core/Parts/PartSettings.h"
#include "Plugin/ParameterCache.h"
#include "PluginRig.h"

namespace
{
using arpe::PartField;
using arpe::PartId;

constexpr double kPlaySeconds = 4.0;
constexpr int kOctave = 12;
constexpr int kHalfScale = 50;

juce::String partId(PartId part, PartField field)
{
    return arpe::ParameterIds::part(part, field);
}

std::vector<int> noteOns(const arpetest::PluginRig& rig, bool withVelocity = false)
{
    std::vector<int> values;
    for (const auto& event : rig.events)
        if (event.isNoteOn)
            values.push_back(withVelocity ? event.velocity : event.note);
    return values;
}

std::vector<int> arpNotes(float transpose, float velocityScale = 100.0f, bool velocities = false)
{
    arpetest::PluginRig rig;
    rig.onlyPart(arpetest::Ids::arpOn);
    rig.set(partId(PartId::Arp, PartField::Transpose), transpose);
    rig.set(partId(PartId::Arp, PartField::Velocity), velocityScale);
    rig.runSeconds(kPlaySeconds);
    return noteOns(rig, velocities);
}
}

TEST_CASE("part helpers transpose, scale and clamp", "[parts]")
{
    arpe::PartSettings part;
    part.transpose = kOctave;
    part.velocityScale = 0.5f;
    CHECK(arpe::transposedNote(part, 60) == 72);
    CHECK(arpe::transposedNote(part, 120) == 127);
    part.transpose = -kOctave;
    CHECK(arpe::transposedNote(part, 5) == 0);
    CHECK(arpe::scaledVelocity(part, 100) == 50);
    CHECK(arpe::scaledVelocity(part, 1) == 1);
    part.velocityScale = 2.0f;
    CHECK(arpe::scaledVelocity(part, 100) == 127);
    part.velocityScale = 0.0f;
    CHECK(arpe::scaledVelocity(part, 100) == 1);
}

TEST_CASE("solo and mute decide which parts are audible", "[parts]")
{
    arpe::PartSettingsSet parts{};
    parts[arpe::indexOf(PartId::Voices)].enabled = true;
    parts[arpe::indexOf(PartId::Arp)].enabled = true;
    parts[arpe::indexOf(PartId::Bass)].enabled = true;

    CHECK(arpe::isAudible(parts, PartId::Voices));
    CHECK_FALSE(arpe::isAudible(parts, PartId::Improv));

    parts[arpe::indexOf(PartId::Arp)].mute = true;
    CHECK_FALSE(arpe::isAudible(parts, PartId::Arp));

    parts[arpe::indexOf(PartId::Bass)].solo = true;
    CHECK(arpe::isAudible(parts, PartId::Bass));
    CHECK_FALSE(arpe::isAudible(parts, PartId::Voices));

    parts[arpe::indexOf(PartId::Arp)].solo = true;
    CHECK_FALSE(arpe::isAudible(parts, PartId::Arp));
}

TEST_CASE("the part parameters fill the part settings", "[parts]")
{
    arpetest::PluginRig rig;
    const arpe::ParameterCache cache{rig.processor->parameters()};

    auto settings = cache.build();
    CHECK(settings.parts[arpe::indexOf(PartId::Voices)].enabled);
    CHECK(settings.parts[arpe::indexOf(PartId::Arp)].enabled);
    CHECK_FALSE(settings.parts[arpe::indexOf(PartId::Improv)].enabled);
    CHECK_FALSE(settings.parts[arpe::indexOf(PartId::Bass)].enabled);
    CHECK_FALSE(settings.parts[arpe::indexOf(PartId::Comp)].enabled);
    CHECK_FALSE(settings.parts[arpe::indexOf(PartId::Drums)].enabled);
    for (const auto& part : settings.parts)
    {
        CHECK_FALSE(part.mute);
        CHECK_FALSE(part.solo);
        CHECK(part.program == arpe::kNoProgramChange);
        CHECK(part.transpose == 0);
        CHECK(part.velocityScale == 1.0f);
    }

    rig.set(partId(PartId::Bass, PartField::Enabled), 1.0f);
    rig.set(partId(PartId::Comp, PartField::Channel), 7.0f);
    rig.set(partId(PartId::Drums, PartField::Transpose), -5.0f);
    rig.set(partId(PartId::Voices, PartField::Velocity), 150.0f);
    rig.set(partId(PartId::Arp, PartField::Solo), 1.0f);
    rig.set(partId(PartId::Improv, PartField::Mute), 1.0f);
    settings = cache.build();
    CHECK(settings.parts[arpe::indexOf(PartId::Bass)].enabled);
    CHECK(settings.parts[arpe::indexOf(PartId::Comp)].channel == 7);
    CHECK(settings.parts[arpe::indexOf(PartId::Drums)].transpose == -5);
    CHECK(settings.parts[arpe::indexOf(PartId::Voices)].velocityScale == 1.5f);
    CHECK(settings.parts[arpe::indexOf(PartId::Arp)].solo);
    CHECK(settings.parts[arpe::indexOf(PartId::Improv)].mute);
}

TEST_CASE("outputPart maps to part mutes", "[parts]")
{
    arpetest::PluginRig rig;
    rig.set(arpetest::Ids::improvOn, 1.0f);
    const arpe::ParameterCache cache{rig.processor->parameters()};

    const auto audible = [&](PartId part) { return arpe::isAudible(cache.build().parts, part); };

    CHECK(audible(PartId::Voices));
    CHECK(audible(PartId::Arp));
    CHECK(audible(PartId::Improv));

    rig.set(arpetest::Ids::outputPart, 1.0f);
    CHECK(audible(PartId::Voices));
    CHECK_FALSE(audible(PartId::Arp));
    CHECK_FALSE(audible(PartId::Improv));

    rig.set(arpetest::Ids::outputPart, 2.0f);
    CHECK_FALSE(audible(PartId::Voices));
    CHECK(audible(PartId::Arp));
    CHECK_FALSE(audible(PartId::Improv));

    rig.set(arpetest::Ids::outputPart, 3.0f);
    CHECK_FALSE(audible(PartId::Voices));
    CHECK_FALSE(audible(PartId::Arp));
    CHECK(audible(PartId::Improv));

    rig.set(arpetest::Ids::outputPart, 0.0f);
    CHECK(audible(PartId::Voices));
    CHECK(audible(PartId::Arp));
    CHECK(audible(PartId::Improv));
}

TEST_CASE("custom routing uses the part channels", "[parts]")
{
    constexpr float kForcedChannel = 7.0f;
    constexpr float kCustomRouting = 3.0f;

    arpetest::PluginRig automatic;
    automatic.onlyPart(arpetest::Ids::arpOn);
    automatic.runSeconds(kPlaySeconds);
    CHECK(automatic.noteOnChannels() == std::set<int>{1});

    arpetest::PluginRig forced;
    forced.onlyPart(arpetest::Ids::arpOn);
    forced.set(arpetest::Ids::routing, kCustomRouting);
    forced.set(partId(PartId::Arp, PartField::Channel), kForcedChannel);
    forced.runSeconds(kPlaySeconds);
    CHECK(forced.noteOnChannels() == std::set<int>{7});

    arpetest::PluginRig voices;
    voices.onlyPart(arpetest::Ids::voicesOn);
    voices.set(arpetest::Ids::routing, kCustomRouting);
    voices.set(partId(PartId::Voices, PartField::Channel), kForcedChannel);
    voices.runSeconds(kPlaySeconds);
    CHECK(voices.noteOnChannels() == std::set<int>{7});
}

TEST_CASE("a part transposes and scales its notes", "[parts]")
{
    const auto base = arpNotes(0.0f);
    const auto shifted = arpNotes(static_cast<float>(kOctave));
    REQUIRE(base.size() > 8);
    REQUIRE(shifted.size() == base.size());
    for (std::size_t index = 0; index < base.size(); ++index)
        CHECK(shifted[index] == base[index] + kOctave);

    const auto baseVelocities = arpNotes(0.0f, 100.0f, true);
    const auto halfVelocities = arpNotes(0.0f, static_cast<float>(kHalfScale), true);
    REQUIRE(halfVelocities.size() == baseVelocities.size());
    for (std::size_t index = 0; index < baseVelocities.size(); ++index)
        CHECK(halfVelocities[index] == std::max(1, static_cast<int>(baseVelocities[index] * 0.5f + 0.5f)));

    arpetest::PluginRig voices;
    voices.onlyPart(arpetest::Ids::voicesOn);
    voices.runSeconds(kPlaySeconds);
    arpetest::PluginRig lowered;
    lowered.onlyPart(arpetest::Ids::voicesOn);
    lowered.set(partId(PartId::Voices, PartField::Transpose), -static_cast<float>(kOctave));
    lowered.runSeconds(kPlaySeconds);
    const auto original = noteOns(voices);
    const auto moved = noteOns(lowered);
    REQUIRE(!original.empty());
    REQUIRE(moved.size() == original.size());
    for (std::size_t index = 0; index < original.size(); ++index)
        CHECK(moved[index] == original[index] - kOctave);
}

TEST_CASE("a muted part is silent and a solo part silences the others", "[parts]")
{
    arpetest::PluginRig muted;
    muted.onlyPart(arpetest::Ids::arpOn);
    muted.set(partId(PartId::Arp, PartField::Mute), 1.0f);
    muted.runSeconds(kPlaySeconds);
    CHECK(muted.noteOnCount() == 0);

    arpetest::PluginRig solo;
    solo.set(partId(PartId::Arp, PartField::Solo), 1.0f);
    solo.runSeconds(kPlaySeconds);
    CHECK(solo.noteOnChannels() == std::set<int>{1});
}
