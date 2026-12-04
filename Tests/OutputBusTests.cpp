#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "PluginRig.h"

namespace
{
using arpe::PartField;
using arpe::PartId;
namespace Ids = arpe::ParameterIds;

constexpr int kAuxBusCount = arpe::kPartCount;
constexpr int kBlock = 512;
constexpr double kRate = 48000.0;

juce::AudioProcessor::BusesLayout layoutOf(const juce::AudioChannelSet& main, const juce::AudioChannelSet& aux)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.outputBuses.add(main);
    for (int bus = 0; bus < kAuxBusCount; ++bus)
        layout.outputBuses.add(aux);
    return layout;
}

void setValue(arpe::PluginProcessor& processor, const juce::String& id, float value)
{
    auto* parameter = processor.parameters().getParameter(id);
    REQUIRE(parameter != nullptr);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void soloPart(arpe::PluginProcessor& processor, PartId part)
{
    setValue(processor, Ids::play, 1.0f);
    setValue(processor, Ids::synthOn, 1.0f);
    setValue(processor, Ids::voicesOn, 1.0f);
    setValue(processor, Ids::arpOn, 1.0f);
    setValue(processor, Ids::improvOn, 1.0f);
    for (const auto band : {PartId::Bass, PartId::Comp, PartId::Drums})
        setValue(processor, arpe::ParameterIds::part(band, PartField::Enabled), 1.0f);
    for (int index = 0; index < arpe::kPartCount; ++index)
    {
        const auto other = static_cast<PartId>(index);
        setValue(processor, arpe::ParameterIds::part(other, PartField::Solo), other == part ? 1.0f : 0.0f);
        setValue(processor, arpe::ParameterIds::part(other, PartField::Reverb), 0.0f);
        setValue(processor, arpe::ParameterIds::part(other, PartField::Delay), 0.0f);
    }
}

struct Energy
{
    float main = 0.0f;
    std::array<float, arpe::kPartCount> parts{};
};

Energy run(arpe::PluginProcessor& processor)
{
    processor.prepareToPlay(kRate, kBlock);
    juce::AudioBuffer<float> buffer(processor.getTotalNumOutputChannels(), kBlock);
    juce::MidiBuffer midi;
    Energy energy;
    constexpr int kBlocks = 400;
    for (int block = 0; block < kBlocks; ++block)
    {
        midi.clear();
        processor.processBlock(buffer, midi);
        energy.main = std::max(energy.main, buffer.getMagnitude(0, 0, kBlock));
        energy.main = std::max(energy.main, buffer.getMagnitude(1, 0, kBlock));
        for (int part = 0; part < arpe::kPartCount; ++part)
        {
            const auto* bus = processor.getBus(false, part + 1);
            if (bus == nullptr || !bus->isEnabled())
                continue;
            const int channel = processor.getChannelIndexInProcessBlockBuffer(false, part + 1, 0);
            float& peak = energy.parts[static_cast<std::size_t>(part)];
            peak = std::max(peak, buffer.getMagnitude(channel, 0, kBlock));
            peak = std::max(peak, buffer.getMagnitude(channel + 1, 0, kBlock));
        }
    }
    return energy;
}
}

TEST_CASE("the plug-in offers a main bus and six disabled part buses", "[outputs]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::unique_ptr<arpe::PluginProcessor> processor;
    {
        const arpetest::ScopedWrapperType scope{juce::AudioProcessor::wrapperType_VST3};
        processor = std::make_unique<arpe::PluginProcessor>();
    }
    REQUIRE(processor->getBusCount(false) == 1 + kAuxBusCount);
    CHECK(processor->getBus(false, 0)->getName() == "Main");
    CHECK(processor->getBus(false, 0)->isEnabled());
    const char* names[] = {"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
    for (int bus = 1; bus <= kAuxBusCount; ++bus)
    {
        CHECK(processor->getBus(false, bus)->getName() == names[bus - 1]);
        CHECK_FALSE(processor->getBus(false, bus)->isEnabled());
    }
}

TEST_CASE("the standalone keeps the main bus only", "[outputs][standalone]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::unique_ptr<arpe::PluginProcessor> processor;
    {
        const arpetest::ScopedWrapperType scope{juce::AudioProcessor::wrapperType_Standalone};
        processor = std::make_unique<arpe::PluginProcessor>();
    }
    CHECK(processor->getBusCount(false) == 1);
}

TEST_CASE("bus layouts are accepted and refused as specified", "[outputs]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::unique_ptr<arpe::PluginProcessor> processor;
    {
        const arpetest::ScopedWrapperType scope{juce::AudioProcessor::wrapperType_VST3};
        processor = std::make_unique<arpe::PluginProcessor>();
    }
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto mono = juce::AudioChannelSet::mono();
    const auto disabled = juce::AudioChannelSet::disabled();

    CHECK(processor->checkBusesLayoutSupported(layoutOf(stereo, disabled)));
    CHECK(processor->checkBusesLayoutSupported(layoutOf(mono, disabled)));
    CHECK(processor->checkBusesLayoutSupported(layoutOf(stereo, stereo)));
    CHECK(processor->checkBusesLayoutSupported(layoutOf(mono, stereo)));
    CHECK_FALSE(processor->checkBusesLayoutSupported(layoutOf(stereo, mono)));
    CHECK_FALSE(processor->checkBusesLayoutSupported(layoutOf(juce::AudioChannelSet::create5point1(), disabled)));
    CHECK_FALSE(processor->checkBusesLayoutSupported(layoutOf(disabled, disabled)));

    auto mixed = layoutOf(stereo, disabled);
    mixed.outputBuses.getReference(3) = stereo;
    CHECK(processor->checkBusesLayoutSupported(mixed));
    mixed.outputBuses.getReference(5) = juce::AudioChannelSet::create5point1();
    CHECK_FALSE(processor->checkBusesLayoutSupported(mixed));
}

TEST_CASE("every part lands in its own bus when enabled and in main otherwise", "[outputs]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    for (int index = 0; index < arpe::kPartCount; ++index)
    {
        const auto part = static_cast<PartId>(index);
        INFO("part " << index);

        std::unique_ptr<arpe::PluginProcessor> processor;
        {
            const arpetest::ScopedWrapperType scope{juce::AudioProcessor::wrapperType_VST3};
            processor = std::make_unique<arpe::PluginProcessor>();
        }
        soloPart(*processor, part);
        const Energy mainOnly = run(*processor);
        CHECK(mainOnly.main > 0.001f);

        auto layout = layoutOf(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
        layout.outputBuses.getReference(index + 1) = juce::AudioChannelSet::stereo();
        REQUIRE(processor->setBusesLayout(layout));
        processor->reset();
        const Energy routed = run(*processor);
        CHECK(routed.parts[static_cast<std::size_t>(index)] > 0.001f);
        CHECK(routed.main == 0.0f);
    }
}

TEST_CASE("effect sends of a routed part return in main", "[outputs]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::unique_ptr<arpe::PluginProcessor> processor;
    {
        const arpetest::ScopedWrapperType scope{juce::AudioProcessor::wrapperType_VST3};
        processor = std::make_unique<arpe::PluginProcessor>();
    }
    soloPart(*processor, PartId::Arp);
    setValue(*processor, arpe::ParameterIds::part(PartId::Arp, PartField::Reverb), 50.0f);
    auto layout = layoutOf(juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    REQUIRE(processor->setBusesLayout(layout));
    const Energy routed = run(*processor);
    CHECK(routed.parts[arpe::indexOf(PartId::Arp)] > 0.001f);
    CHECK(routed.main > 0.0f);
    CHECK(routed.parts[arpe::indexOf(PartId::Voices)] == 0.0f);
}
