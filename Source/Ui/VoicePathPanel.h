#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Constants.h"
#include "Core/Snapshot/ChordVoiceSnapshot.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
class MetalLookAndFeel;

class VoicePathPanel final : public juce::Component
{
public:
    VoicePathPanel(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme);

    void update(const ChordVoiceSnapshot& snapshot, int activeVoices);
    void paint(juce::Graphics& g) override;
    void resized() override;

    const juce::String& motionText(int voice) const { return motions[static_cast<std::size_t>(voice)]; }
    bool isVoiceEnabled(int voice) const;

private:
    juce::Rectangle<int> columnArea(int voice) const;
    juce::Rectangle<int> motionArea(int voice) const;

    MetalLookAndFeel& lookAndFeel;
    std::array<std::unique_ptr<ParameterControl>, kMaxVoices> styles;
    std::array<juce::String, kMaxVoices> motions;
    int enabledVoices = kMaxVoices;
};
}
