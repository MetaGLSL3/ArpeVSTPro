#include "Ui/PluginEditor.h"

#include "Plugin/PluginProcessor.h"

namespace arpe
{
namespace
{
const juce::Colour kInkColour{0xff1c1e22};
}

PluginEditor::PluginEditor(PluginProcessor& processor) : juce::AudioProcessorEditor(processor)
{
    setSize(kDefaultWidth, kDefaultHeight);
}

void PluginEditor::paint(juce::Graphics& graphics)
{
    graphics.fillAll(kInkColour);
}
}
