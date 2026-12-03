#include "Ui/AboutPanel.h"

#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kPadding = 20;
constexpr int kLogoSize = 64;
constexpr int kTitleHeight = 34;
constexpr int kLineHeight = 22;
constexpr int kHeaderHeight = kPadding + kLogoSize + kPadding;
constexpr float kTitleFontHeight = 28.0f;
constexpr float kBodyFontHeight = 15.0f;
}

const juce::String AboutPanel::copyrightLine{"Copyright (c) 2026 Patrick JAILLET - MetaGLSL"};

juce::String AboutPanel::versionText()
{
    return "Version " + juce::String(JucePlugin_VersionString);
}

juce::String AboutPanel::licenseSummary()
{
    return "ArpeVST Pro is free software distributed under the ArpeVST Pro Free Source-Available License. "
           "You may use it at no cost and share it free of charge under the same license, keeping the name, "
           "copyright notice and license intact. Selling it or including it in a paid product requires the "
           "owner's written permission. Music and MIDI you create with it are yours. "
           "The software is provided as is, without warranty. See the LICENSE file for the full terms.";
}

juce::String AboutPanel::thirdPartyNotices()
{
    return "Third-party components\n\n"
           "JUCE - https://juce.com\n"
           "Licensed under the JUCE 9 licence (Starter tier). https://juce.com/legal/juce-9-licence/\n\n"
           "VST3 SDK - Copyright (c) Steinberg Media Technologies GmbH\n"
           "Licensed under the MIT License. VST is a registered trademark of Steinberg Media Technologies GmbH.";
}

AboutPanel::AboutPanel(MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    setTitle("About ArpeVST Pro");
    notices.setMultiLine(true, true);
    notices.setReadOnly(true);
    notices.setScrollbarsShown(true);
    notices.setText(licenseSummary() + "\n\n" + thirdPartyNotices(), false);
    ParameterControl::describe(notices, "License and notices", "License summary and third-party notices");
    addAndMakeVisible(notices);
    setSize(kWidth, kHeight);
}

void AboutPanel::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark);
    lookAndFeel.drawLogo(g, juce::Rectangle<int>(kPadding, kPadding, kLogoSize, kLogoSize).toFloat());

    const int textX = kPadding + kLogoSize + kPadding;
    const int textWidth = getWidth() - textX - kPadding;
    g.setColour(lookAndFeel.textColourOn(PanelTexture::Dark));
    g.setFont(juce::Font(juce::FontOptions(kTitleFontHeight, juce::Font::bold)));
    g.drawText(JucePlugin_Name, textX, kPadding, textWidth, kTitleHeight, juce::Justification::centredLeft);
    g.setFont(juce::Font(juce::FontOptions(kBodyFontHeight)));
    g.drawText(versionText(), textX, kPadding + kTitleHeight, textWidth, kLineHeight,
               juce::Justification::centredLeft);
    g.drawText(copyrightLine, kPadding, kHeaderHeight, getWidth() - 2 * kPadding, kLineHeight,
               juce::Justification::centredLeft);
}

void AboutPanel::resized()
{
    notices.setBounds(getLocalBounds().reduced(kPadding).withTrimmedTop(kHeaderHeight + kLineHeight));
}
}
