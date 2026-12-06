#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>
#include <vector>

#include "Plugin/Midi/ProgramChangeSender.h"
#include "Plugin/PerformanceEngine.h"
#include "PluginRig.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/MixerPanel.h"

namespace
{
using arpe::PartField;
using arpe::PartId;

constexpr int kControllerStatus = 0xB0;
constexpr int kProgramStatus = 0xC0;
constexpr int kNoteOnStatus = 0x90;
constexpr int kNoteOffStatus = 0x80;
constexpr int kStatusMask = 0xF0;
constexpr float kCustomRouting = 3.0f;

struct RawMessage
{
    std::int64_t sample;
    int status;
    int channel;
    int first;
    int second;
};

juce::String partId(PartId part, PartField field)
{
    return arpe::ParameterIds::part(part, field);
}

class RawRig
{
public:
    RawRig()
    {
        processor->prepareToPlay(kRate, kBlock);
        midi.ensureSize(arpe::PluginProcessor::kMidiReservationBytes);
        set(arpetest::Ids::play, 1.0f);
        set(arpetest::Ids::hostSync, 0.0f);
    }

    void set(const juce::String& identifier, float value)
    {
        auto* parameter = processor->parameters().getParameter(identifier);
        REQUIRE(parameter != nullptr);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    }

    void process(int blocks)
    {
        for (int block = 0; block < blocks; ++block)
        {
            audio.setSize(2, kBlock, false, false, true);
            midi.clear();
            processor->processBlock(audio, midi);
            for (const auto metadata : midi)
            {
                const auto message = metadata.getMessage();
                const auto* data = message.getRawData();
                messages.push_back({position + metadata.samplePosition, data[0] & kStatusMask,
                                    message.getChannel(), message.getRawDataSize() > 1 ? data[1] : 0,
                                    message.getRawDataSize() > 2 ? data[2] : 0});
            }
            position += kBlock;
        }
    }

    std::vector<RawMessage> onChannel(int channel, bool notes) const
    {
        std::vector<RawMessage> result;
        for (const auto& message : messages)
            if (message.channel == channel &&
                (message.status == kNoteOnStatus || message.status == kNoteOffStatus) == notes)
                result.push_back(message);
        return result;
    }

    static constexpr double kRate = 48000.0;
    static constexpr int kBlock = 512;
    std::unique_ptr<arpe::PluginProcessor> processor = std::make_unique<arpe::PluginProcessor>();
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer midi;
    std::vector<RawMessage> messages;
    std::int64_t position = 0;
};

arpe::PartPrograms programsWith(int program, int volume)
{
    arpe::PartPrograms programs{};
    auto& arp = programs[arpe::indexOf(PartId::Arp)];
    arp.active = true;
    arp.channels.push_back(1);
    arp.program = program;
    arp.bankMsb = 3;
    arp.bankLsb = 4;
    arp.volume = volume;
    arp.pan = -10;
    return programs;
}

std::vector<std::pair<int, int>> summary(const arpe::MidiControlMessages& messages)
{
    constexpr int kProgramMarker = -1;
    std::vector<std::pair<int, int>> result;
    for (const auto& message : messages)
    {
        const bool program = message.kind == arpe::ControlKind::ProgramChange;
        result.emplace_back(program ? kProgramMarker : message.number, program ? message.number : message.value);
    }
    return result;
}
}

TEST_CASE("the program change sender emits bank, program, volume and pan once per change", "[parts][mixer]")
{
    arpe::ProgramChangeSender sender;
    arpe::MidiControlMessages output;
    const std::vector<std::pair<int, int>> full{{0, 3}, {32, 4}, {-1, 5}, {7, 90}, {10, 54}};

    sender.send(programsWith(5, 90), output);
    CHECK(summary(output) == full);

    output.clear();
    sender.send(programsWith(5, 90), output);
    CHECK(output.size() == 0);

    sender.send(programsWith(5, 80), output);
    CHECK(output.size() == full.size());

    output.clear();
    sender.send(programsWith(arpe::kNoProgramChange, 80), output);
    CHECK(summary(output) == std::vector<std::pair<int, int>>{{7, 80}, {10, 54}});

    output.clear();
    sender.requestResend();
    sender.send(programsWith(arpe::kNoProgramChange, 80), output);
    CHECK(output.size() == 2);
}

TEST_CASE("program changes reach the MIDI output before the part's notes and only after changes", "[parts][mixer]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    RawRig rig;
    rig.set(partId(PartId::Arp, PartField::Program), 6.0f);
    rig.set(partId(PartId::Arp, PartField::BankMsb), 2.0f);
    rig.set(partId(PartId::Arp, PartField::Volume), 90.0f);
    rig.process(100);

    const auto controls = rig.onChannel(1, false);
    REQUIRE(controls.size() == 5);
    CHECK(controls[0].status == kControllerStatus);
    CHECK(controls[0].first == 0);
    CHECK(controls[0].second == 2);
    CHECK(controls[1].first == 32);
    CHECK(controls[2].status == kProgramStatus);
    CHECK(controls[2].first == 5);
    CHECK(controls[3].first == 7);
    CHECK(controls[3].second == 90);
    CHECK(controls[4].first == 10);
    CHECK(controls[4].second == 64);

    const auto notes = rig.onChannel(1, true);
    REQUIRE_FALSE(notes.empty());
    const auto lastControl = std::find_if(rig.messages.begin(), rig.messages.end(), [](const RawMessage& message) {
        return message.channel == 1 && message.status == kControllerStatus && message.first == 10;
    });
    const auto firstNote = std::find_if(rig.messages.begin(), rig.messages.end(), [](const RawMessage& message) {
        return message.channel == 1 && message.status == kNoteOnStatus;
    });
    CHECK(lastControl < firstNote);

    rig.set(partId(PartId::Arp, PartField::Pan), 20.0f);
    rig.process(100);
    const auto after = rig.onChannel(1, false);
    REQUIRE(after.size() == 10);
    CHECK(after[9].second == 84);

    rig.set(arpetest::Ids::play, 0.0f);
    rig.process(4);
    rig.set(arpetest::Ids::play, 1.0f);
    rig.process(4);
    CHECK(rig.onChannel(1, false).size() == 15);
}

TEST_CASE("solo and mute filter every combination of two parts", "[parts][mixer]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const std::array<int, arpe::kPartCount> channels{3, 1, 2, 4, 5, 10};
    for (int first = 0; first < arpe::kPartCount; ++first)
        for (int second = first + 1; second < arpe::kPartCount; ++second)
            for (const auto field : {PartField::Solo, PartField::Mute})
            {
                arpetest::PluginRig rig;
                rig.set(arpetest::Ids::routing, kCustomRouting);
                for (int part = 0; part < arpe::kPartCount; ++part)
                    rig.set(partId(static_cast<PartId>(part), PartField::Enabled), 1.0f);
                rig.set(partId(static_cast<PartId>(first), field), 1.0f);
                rig.set(partId(static_cast<PartId>(second), field), 1.0f);
                rig.runSeconds(2.0);

                const auto heard = rig.noteOnChannels();
                const std::set<int> pair{channels[static_cast<std::size_t>(first)],
                                         channels[static_cast<std::size_t>(second)]};
                INFO("parts " << first << " and " << second << (field == PartField::Solo ? " solo" : " mute"));
                REQUIRE_FALSE(heard.empty());
                for (const int channel : heard)
                    CHECK(pair.contains(channel) == (field == PartField::Solo));
            }
}

TEST_CASE("part transpose and velocity scale reach the output inside the MIDI limits", "[parts][mixer]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto velocities = [](float scale, float transpose) {
        arpetest::PluginRig rig;
        rig.onlyPart(arpetest::Ids::arpOn);
        rig.set(partId(PartId::Arp, PartField::Velocity), scale);
        rig.set(partId(PartId::Arp, PartField::Transpose), transpose);
        rig.runSeconds(2.0);
        std::vector<std::pair<int, int>> result;
        for (const auto& event : rig.events)
            if (event.isNoteOn)
                result.emplace_back(event.note, event.velocity);
        return result;
    };
    const auto base = velocities(100.0f, 0.0f);
    const auto loud = velocities(150.0f, 24.0f);
    const auto soft = velocities(25.0f, -24.0f);
    REQUIRE(base.size() == loud.size());
    REQUIRE(base.size() == soft.size());
    REQUIRE_FALSE(base.empty());
    for (std::size_t index = 0; index < base.size(); ++index)
    {
        CHECK(loud[index].first == std::min(127, base[index].first + 24));
        CHECK(soft[index].first == std::max(0, base[index].first - 24));
        CHECK(loud[index].second >= base[index].second);
        CHECK(loud[index].second <= 127);
        CHECK(soft[index].second >= 1);
        CHECK(soft[index].second <= base[index].second);
    }
}

TEST_CASE("custom routing sends every part on its own channel", "[parts][mixer]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto channelsHeard = [](bool moved) {
        arpetest::PluginRig rig;
        rig.set(arpetest::Ids::routing, kCustomRouting);
        for (int part = 0; part < arpe::kPartCount; ++part)
        {
            rig.set(partId(static_cast<PartId>(part), PartField::Enabled), 1.0f);
            if (moved)
                rig.set(partId(static_cast<PartId>(part), PartField::Channel), static_cast<float>(11 + part));
        }
        rig.runSeconds(12.0);
        return rig.noteOnChannels();
    };
    CHECK(channelsHeard(false) == std::set<int>{1, 2, 3, 4, 5, 10});
    CHECK(channelsHeard(true) == std::set<int>{11, 12, 13, 14, 15, 16});
}

TEST_CASE("the mixer shows vertical channel strips with every control", "[parts][mixer][ui]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpetest::PluginRig rig;
    arpe::MetalLookAndFeel theme;
    arpe::MixerTab tab{rig.processor->parameters(), theme};
    tab.setBounds(0, 0, 300, 400);
    auto* viewport = dynamic_cast<juce::Viewport*>(tab.getChildComponent(0));
    REQUIRE(viewport != nullptr);
    CHECK(viewport->canScrollHorizontally());
    CHECK(viewport->canScrollVertically());
    CHECK(viewport->getHorizontalScrollBar().isVisible());
    CHECK(viewport->getVerticalScrollBar().isVisible());
    CHECK(tab.panel().preferredWidth() > viewport->getMaximumVisibleWidth());
    CHECK(tab.panel().preferredHeight() > viewport->getMaximumVisibleHeight());

    arpe::MixerPanel mixer{rig.processor->parameters(), theme};
    for (int part = 0; part < arpe::kPartCount; ++part)
    {
        auto& strip = mixer.strip(static_cast<PartId>(part));
        for (const auto field : {PartField::Enabled, PartField::Mute, PartField::Solo, PartField::Channel,
                                 PartField::Program, PartField::Transpose, PartField::Velocity, PartField::Volume,
                                 PartField::Pan, PartField::Instrument, PartField::Level, PartField::PanInternal,
                                 PartField::Reverb, PartField::Delay})
        {
            auto* control = strip.controlFor(field);
            REQUIRE(control != nullptr);
            CHECK(control->getComponentID() == partId(static_cast<PartId>(part), field));
        }
        auto* level = dynamic_cast<juce::Slider*>(strip.controlFor(PartField::Level));
        REQUIRE(level != nullptr);
        CHECK(level->getSliderStyle() == juce::Slider::LinearVertical);
        CHECK(strip.levelMeter().getHeight() > strip.levelMeter().getWidth());
    }
    CHECK(mixer.strip(PartId::Arp).getX() > mixer.strip(PartId::Voices).getX());

    auto* picker = dynamic_cast<arpe::ProgramPicker*>(mixer.strip(PartId::Comp).controlFor(PartField::Program));
    REQUIRE(picker != nullptr);
    const auto names = picker->names();
    CHECK(names.size() == 129);
    const auto pianos = arpe::ProgramPicker::matches(names, "piano");
    CHECK(pianos.size() == 6);
    CHECK(arpe::ProgramPicker::matches(names, "").size() == 129);
    picker->choose(pianos.front());
    CHECK(picker->getButtonText() == "Acoustic Grand Piano");
    CHECK(rig.processor->parameters().getParameter(partId(PartId::Comp, PartField::Program))->getValue() > 0.0f);

    auto* drums = dynamic_cast<arpe::ProgramPicker*>(mixer.strip(PartId::Drums).controlFor(PartField::Program));
    REQUIRE(drums != nullptr);
    CHECK(drums->names().size() == 9);
    CHECK(drums->names()[7] == "Brush");
}
