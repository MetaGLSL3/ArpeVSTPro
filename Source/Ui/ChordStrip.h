#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Snapshot/ChordVoiceSnapshot.h"

namespace arpe
{
class MetalLookAndFeel;

juce::String chordName(int root, int quality);

class ChordStrip final : public juce::Component
{
public:
    explicit ChordStrip(MetalLookAndFeel& theme);

    void update(const ChordVoiceSnapshot& snapshot);
    void paint(juce::Graphics& g) override;

    const juce::String& previousName() const noexcept { return previous; }
    const juce::String& currentName() const noexcept { return current; }
    const juce::String& nextName() const noexcept { return next; }
    float progress() const noexcept { return progressFraction; }

private:
    juce::Rectangle<int> progressArea() const;
    int progressWidth() const;

    MetalLookAndFeel& lookAndFeel;
    juce::String previous;
    juce::String current;
    juce::String next;
    float progressFraction = 0.0f;
};
}
