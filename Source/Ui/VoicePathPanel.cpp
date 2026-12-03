#include "Ui/VoicePathPanel.h"

#include "Plugin/Parameters.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 4;
constexpr int kColourBarHeight = 4;
constexpr int kMotionHeight = 22;
constexpr float kMotionFontHeight = 14.0f;
constexpr float kDisabledAlpha = 0.35f;
const juce::String kNoMotion{"-"};
}

VoicePathPanel::VoicePathPanel(juce::AudioProcessorValueTreeState& state, MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    setTitle("Voice paths");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        auto& style = styles[static_cast<std::size_t>(voice)];
        style = std::make_unique<ParameterControl>(state, ParameterIds::voiceStyle(voice),
                                                   theme.textColourOn(PanelTexture::Dark));
        addAndMakeVisible(*style);
        motions[static_cast<std::size_t>(voice)] = kNoMotion;
    }
}

bool VoicePathPanel::isVoiceEnabled(int voice) const
{
    return styles[static_cast<std::size_t>(voice)]->isEnabled();
}

juce::Rectangle<int> VoicePathPanel::columnArea(int voice) const
{
    const int width = getWidth() / kMaxVoices;
    return {voice * width, 0, width, getHeight()};
}

juce::Rectangle<int> VoicePathPanel::motionArea(int voice) const
{
    return columnArea(voice).reduced(kPadding, 0).removeFromBottom(kMotionHeight);
}

void VoicePathPanel::update(const ChordVoiceSnapshot& snapshot, int activeVoices)
{
    if (activeVoices != enabledVoices)
    {
        enabledVoices = activeVoices;
        for (int voice = 0; voice < kMaxVoices; ++voice)
            styles[static_cast<std::size_t>(voice)]->setEnabled(voice < enabledVoices);
        repaint();
    }

    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        const auto& state = snapshot.voices[static_cast<std::size_t>(voice)];
        const auto text = voice < snapshot.voiceCount && voice < enabledVoices
                              ? noteName(state.currentNote) + juce::String(juce::CharPointer_UTF8(" \xe2\x86\x92 ")) +
                                    noteName(state.targetNote)
                              : kNoMotion;
        auto& motion = motions[static_cast<std::size_t>(voice)];
        if (text != motion)
        {
            motion = text;
            repaint(motionArea(voice));
        }
    }
}

void VoicePathPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);
    g.setFont(juce::Font(juce::FontOptions(kMotionFontHeight)));

    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        const bool enabled = voice < enabledVoices;
        const auto colour = Palette::voices[static_cast<std::size_t>(voice)];
        const auto column = columnArea(voice).reduced(kPadding, 0);

        g.setColour(enabled ? colour : colour.withAlpha(kDisabledAlpha));
        g.fillRect(column.withHeight(kColourBarHeight).translated(0, kPadding));
        g.setColour(enabled ? lookAndFeel.textColourOn(PanelTexture::Dark)
                            : lookAndFeel.textColourOn(PanelTexture::Dark).withAlpha(kDisabledAlpha));
        g.drawText(motions[static_cast<std::size_t>(voice)], motionArea(voice), juce::Justification::centred);
    }
}

void VoicePathPanel::resized()
{
    for (int voice = 0; voice < kMaxVoices; ++voice)
    {
        auto column = columnArea(voice).reduced(kPadding, 0);
        column.removeFromTop(kColourBarHeight + kPadding);
        styles[static_cast<std::size_t>(voice)]->setBounds(column.removeFromTop(ParameterControl::kChoiceHeight));
    }
}
}
