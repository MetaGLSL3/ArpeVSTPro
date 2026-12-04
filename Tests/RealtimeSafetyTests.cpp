#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>

#include "AllocationGuard.h"
#include "Core/Random.h"
#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateSerializer.h"

TEST_CASE("processBlock never allocates", "[realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    constexpr int kBlocks = 20000;
    constexpr int kPreparedBlockSize = 512;
    constexpr int kLargestBlockSize = 1500;
    constexpr int kProgressionChangeInterval = 400;
    constexpr int kParameterChangesPerBlock = 3;
    constexpr int kMaximumInputEvents = 6;
    constexpr int kLowestInputNote = 36;
    constexpr int kInputNoteSpread = 48;
    constexpr int kBypassInterval = 997;
    constexpr int kLiveSourceIndex = 1;

    auto processor = std::make_unique<arpe::PluginProcessor>();
    processor->prepareToPlay(48000.0, kPreparedBlockSize);

    auto& parameters = processor->getParameters();
    auto* play = processor->parameters().getParameter(arpe::ParameterIds::play);
    auto* improv = processor->parameters().getParameter(arpe::ParameterIds::improvOn);
    auto* bass =
        processor->parameters().getParameter(arpe::ParameterIds::part(arpe::PartId::Bass, arpe::PartField::Enabled));
    auto* comp =
        processor->parameters().getParameter(arpe::ParameterIds::part(arpe::PartId::Comp, arpe::PartField::Enabled));
    auto* drums =
        processor->parameters().getParameter(arpe::ParameterIds::part(arpe::PartId::Drums, arpe::PartField::Enabled));
    auto* synth = processor->parameters().getParameter(arpe::ParameterIds::synthOn);
    auto* source = processor->parameters().getParameter(arpe::ParameterIds::chordSource);
    play->setValueNotifyingHost(1.0f);
    synth->setValueNotifyingHost(1.0f);

    juce::AudioBuffer<float> audio(2, kLargestBlockSize);
    juce::MidiBuffer midi;
    midi.ensureSize(arpe::PluginProcessor::kMidiReservationBytes);

    arpe::Random random{2026};
    arpe::testing::AllocationGuard::resetCount();
    std::size_t allocations = 0;
    int processedNotes = 0;

    for (int block = 0; block < kBlocks; ++block)
    {
        for (int change = 0; change < kParameterChangesPerBlock; ++change)
        {
            auto* parameter = parameters[random.nextInt(parameters.size())];
            parameter->setValueNotifyingHost(random.nextFloat());
        }
        play->setValueNotifyingHost(1.0f);
        improv->setValueNotifyingHost(1.0f);
        bass->setValueNotifyingHost(1.0f);
        comp->setValueNotifyingHost(1.0f);
        drums->setValueNotifyingHost(1.0f);
        if (block % 2 == 0)
            source->setValueNotifyingHost(source->convertTo0to1(static_cast<float>(kLiveSourceIndex)));

        if (block % kProgressionChangeInterval == 0)
            processor->loadFactoryProgression(random.nextInt(static_cast<int>(arpe::kFactoryProgressions.size())));

        const int numSamples = 1 + random.nextInt(kLargestBlockSize);
        audio.setSize(2, numSamples, false, false, true);
        midi.clear();
        for (int event = random.nextInt(kMaximumInputEvents + 1); event > 0; --event)
        {
            const int note = kLowestInputNote + random.nextInt(kInputNoteSpread);
            const int offset = random.nextInt(numSamples);
            const auto message = random.nextInt(2) == 0
                                     ? juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(100))
                                     : juce::MidiMessage::noteOff(1, note);
            midi.addEvent(message, offset);
        }

        {
            const arpe::testing::AllocationGuard guard;
            if (block % kBypassInterval == 0)
                processor->processBlockBypassed(audio, midi);
            else
                processor->processBlock(audio, midi);
            allocations += arpe::testing::AllocationGuard::allocations();
            arpe::testing::AllocationGuard::resetCount();
        }

        processedNotes += midi.getNumEvents();
    }

    CHECK(processedNotes > 1000);
    CHECK(allocations == 0);
}

TEST_CASE("allocation guard counts allocations made under it", "[realtime]")
{
    arpe::testing::AllocationGuard::resetCount();
    std::size_t counted = 0;
    {
        const arpe::testing::AllocationGuard guard;
        const auto value = std::make_unique<int>(1);
        counted = arpe::testing::AllocationGuard::allocations();
    }
    const auto outside = std::make_unique<int>(2);

    CHECK(counted == 1);
    CHECK(arpe::testing::AllocationGuard::allocations() == 1);
}
