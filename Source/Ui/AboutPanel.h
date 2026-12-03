#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace arpe
{
class MetalLookAndFeel;

class AboutPanel final : public juce::Component
{
public:
    static constexpr int kWidth = 520;
    static constexpr int kHeight = 440;
    static const juce::String copyrightLine;

    explicit AboutPanel(MetalLookAndFeel& theme);

    void paint(juce::Graphics& g) override;
    void resized() override;

    static juce::String versionText();
    static juce::String licenseSummary();
    static juce::String thirdPartyNotices();

private:
    MetalLookAndFeel& lookAndFeel;
    juce::TextEditor notices;
};
}
