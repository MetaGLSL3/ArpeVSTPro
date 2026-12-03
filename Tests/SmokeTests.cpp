#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Core/Theory/Note.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/PluginEditor.h"

TEST_CASE("pitch class wraps negative and positive notes", "[smoke]")
{
    CHECK(arpe::pitchClassOf(60) == 0);
    CHECK(arpe::pitchClassOf(61) == 1);
    CHECK(arpe::pitchClassOf(-1) == 11);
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
