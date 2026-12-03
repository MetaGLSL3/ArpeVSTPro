#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <thread>
#include <type_traits>

#include "Core/FixedVector.h"
#include "Core/Random.h"
#include "Core/Theory/Note.h"
#include "Core/TripleBuffer.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/PluginEditor.h"

namespace
{
struct StressPayload
{
    std::uint64_t sequence;
    std::array<std::uint64_t, 8> values;
    std::uint64_t checksum;
};

constexpr std::uint64_t kChecksumMultiplier = 0x100000001b3ULL;

std::uint64_t checksumOf(const StressPayload& payload)
{
    std::uint64_t checksum = payload.sequence * kChecksumMultiplier;
    for (const auto value : payload.values)
        checksum = (checksum ^ value) * kChecksumMultiplier;
    return checksum;
}
}

static_assert(std::is_trivially_copyable_v<arpe::FixedVector<int, 4>>);

TEST_CASE("pitch class wraps negative and positive notes", "[smoke]")
{
    CHECK(arpe::pitchClassOf(60) == 0);
    CHECK(arpe::pitchClassOf(61) == 1);
    CHECK(arpe::pitchClassOf(-1) == 11);
}

TEST_CASE("fixed vector refuses values past its capacity", "[smoke]")
{
    arpe::FixedVector<int, 3> values;
    CHECK(values.push_back(1));
    CHECK(values.push_back(2));
    CHECK(values.push_back(3));
    CHECK_FALSE(values.push_back(4));
    CHECK(values.size() == 3);
    CHECK(values[1] == 2);

    int sum = 0;
    for (const int value : values)
        sum += value;
    CHECK(sum == 6);

    values.clear();
    CHECK(values.size() == 0);
    CHECK(values.begin() == values.end());
}

TEST_CASE("random sequence is reproducible from its seed", "[smoke]")
{
    arpe::Random first{42};
    arpe::Random second{42};
    arpe::Random other{43};
    int mismatches = 0;
    int collisions = 0;

    for (int index = 0; index < 1000; ++index)
    {
        const auto value = first.nextUInt64();
        mismatches += value != second.nextUInt64() ? 1 : 0;
        collisions += value == other.nextUInt64() ? 1 : 0;
    }

    CHECK(mismatches == 0);
    CHECK(collisions == 0);
}

TEST_CASE("random values stay in their ranges", "[smoke]")
{
    arpe::Random random{7};
    std::array<int, 5> hits{};
    bool floatsInRange = true;
    bool integersInRange = true;

    for (int index = 0; index < 100000; ++index)
    {
        const float value = random.nextFloat();
        floatsInRange = floatsInRange && value >= 0.0f && value < 1.0f;

        const int integer = random.nextInt(5);
        integersInRange = integersInRange && integer >= 0 && integer < 5;
        if (integer >= 0 && integer < 5)
            ++hits[static_cast<std::size_t>(integer)];
    }

    CHECK(floatsInRange);
    CHECK(integersInRange);
    for (const int count : hits)
        CHECK(count > 15000);
    CHECK(random.nextInt(0) == 0);
}

TEST_CASE("position mix is deterministic and position dependent", "[smoke]")
{
    CHECK(arpe::Random::mix(1, 2, 3) == arpe::Random::mix(1, 2, 3));
    CHECK(arpe::Random::mix(1, 2, 3) != arpe::Random::mix(1, 3, 2));
    CHECK(arpe::Random::mix(1, 2, 3) != arpe::Random::mix(2, 2, 3));
    CHECK(arpe::Random::mix(1, 2, 3) != arpe::Random::mix(1, 2, 4));
}

TEST_CASE("triple buffer never delivers a torn snapshot", "[smoke][concurrency]")
{
    constexpr std::uint64_t kPublications = 1'000'000;
    auto buffer = std::make_unique<arpe::TripleBuffer<StressPayload>>();

    std::thread producer([&buffer] {
        for (std::uint64_t sequence = 1; sequence <= kPublications; ++sequence)
        {
            StressPayload& slot = buffer->writeSlot();
            slot.sequence = sequence;
            for (std::size_t index = 0; index < slot.values.size(); ++index)
                slot.values[index] = sequence * (index + 1);
            slot.checksum = checksumOf(slot);
            buffer->publish();
        }
    });

    std::uint64_t lastSequence = 0;
    std::uint64_t tornReads = 0;
    std::uint64_t staleReads = 0;
    std::uint64_t reads = 0;

    while (lastSequence < kPublications)
    {
        if (!buffer->pull())
            continue;

        const StressPayload& snapshot = buffer->readSlot();
        tornReads += checksumOf(snapshot) != snapshot.checksum ? 1 : 0;
        staleReads += snapshot.sequence <= lastSequence ? 1 : 0;
        lastSequence = snapshot.sequence;
        ++reads;
    }

    producer.join();

    CHECK(tornReads == 0);
    CHECK(staleReads == 0);
    CHECK(reads > 0);
    CHECK(lastSequence == kPublications);
}

TEST_CASE("processor reports its identity", "[smoke]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpe::PluginProcessor processor;

    CHECK(processor.getName() == "ArpeVST Pro");
    CHECK(processor.acceptsMidi());
    CHECK(processor.producesMidi());
    CHECK_FALSE(processor.isMidiEffect());
}

TEST_CASE("editor opens at 1280 by 800", "[smoke]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpe::PluginProcessor processor;
    const std::unique_ptr<juce::AudioProcessorEditor> editor{processor.createEditorIfNeeded()};

    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == arpe::PluginEditor::kDefaultWidth);
    CHECK(editor->getHeight() == arpe::PluginEditor::kDefaultHeight);
}
