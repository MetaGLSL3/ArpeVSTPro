#include "Plugin/PluginProcessor.h"

#include "Ui/PluginEditor.h"

namespace arpe
{
namespace
{
constexpr int kSingleProgram = 1;
constexpr int kOnlyProgramIndex = 0;
constexpr double kNoTailSeconds = 0.0;
}

PluginProcessor::BusesProperties PluginProcessor::makeBusesProperties()
{
    return BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
}

PluginProcessor::PluginProcessor() : juce::AudioProcessor(makeBusesProperties())
{
}

void PluginProcessor::prepareToPlay(double, int)
{
}

void PluginProcessor::releaseResources()
{
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    const bool outputIsMonoOrStereo =
        output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
    return outputIsMonoOrStereo && layouts.getMainInputChannelSet().isDisabled();
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    midiMessages.clear();
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor(*this);
}

bool PluginProcessor::hasEditor() const
{
    return true;
}

const juce::String PluginProcessor::getName() const
{
    return JucePlugin_Name;
}

bool PluginProcessor::acceptsMidi() const
{
    return true;
}

bool PluginProcessor::producesMidi() const
{
    return true;
}

bool PluginProcessor::isMidiEffect() const
{
    return false;
}

double PluginProcessor::getTailLengthSeconds() const
{
    return kNoTailSeconds;
}

int PluginProcessor::getNumPrograms()
{
    return kSingleProgram;
}

int PluginProcessor::getCurrentProgram()
{
    return kOnlyProgramIndex;
}

void PluginProcessor::setCurrentProgram(int)
{
}

const juce::String PluginProcessor::getProgramName(int)
{
    return {};
}

void PluginProcessor::changeProgramName(int, const juce::String&)
{
}

void PluginProcessor::getStateInformation(juce::MemoryBlock&)
{
}

void PluginProcessor::setStateInformation(const void*, int)
{
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new arpe::PluginProcessor();
}
