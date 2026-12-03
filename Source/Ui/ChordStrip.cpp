#include "Ui/ChordStrip.h"

#include <algorithm>

#include "Core/Theory/ChordParser.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr int kProgressHeight = 6;
constexpr int kProgressInset = 8;
constexpr int kColumns = 3;
constexpr float kNameFontHeight = 22.0f;
constexpr float kCaptionFontHeight = 12.0f;
constexpr int kCaptionWidth = 70;
constexpr float kDefaultChordBeats = 4.0f;
const juce::String kNoChord{"-"};
}

juce::String chordName(int root, int quality)
{
    const Chord chord{static_cast<std::uint8_t>(root), static_cast<std::uint8_t>(root),
                      static_cast<ChordQuality>(quality)};
    return juce::String(ChordParser::formatChordSlot({chord, kDefaultChordBeats}));
}

ChordStrip::ChordStrip(MetalLookAndFeel& theme) : lookAndFeel(theme), previous(kNoChord), current(kNoChord), next(kNoChord)
{
    setTitle("Chord strip");
    setDescription("Previous, current and next chord with the progress to the next change");
}

juce::Rectangle<int> ChordStrip::progressArea() const
{
    return getLocalBounds().reduced(kProgressInset, 0).removeFromBottom(kProgressHeight + kProgressInset / 2)
        .removeFromTop(kProgressHeight);
}

int ChordStrip::progressWidth() const
{
    return juce::roundToInt(static_cast<float>(progressArea().getWidth()) * progressFraction);
}

void ChordStrip::update(const ChordVoiceSnapshot& snapshot)
{
    const bool hasChord = snapshot.voiceCount > 0;
    const auto newCurrent = hasChord ? chordName(snapshot.currentRoot, snapshot.currentQuality) : kNoChord;
    const auto newNext = hasChord ? chordName(snapshot.nextRoot, snapshot.nextQuality) : kNoChord;
    const float newProgress = snapshot.chordLength > 0.0f
                                  ? std::clamp(static_cast<float>(snapshot.beatInChord) / snapshot.chordLength, 0.0f, 1.0f)
                                  : 0.0f;

    if (newCurrent != current || newNext != next)
    {
        if (newCurrent != current && current != kNoChord)
            previous = current;
        current = newCurrent;
        next = newNext;
        progressFraction = newProgress;
        repaint();
        return;
    }

    const int oldWidth = progressWidth();
    progressFraction = newProgress;
    if (progressWidth() != oldWidth)
        repaint(progressArea());
}

void ChordStrip::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);

    auto names = getLocalBounds().withTrimmedBottom(kProgressHeight + kProgressInset);
    const int columnWidth = names.getWidth() / kColumns;
    const struct
    {
        const juce::String& caption;
        const juce::String& name;
        juce::Colour colour;
    } columns[kColumns]{{"Previous", previous, lookAndFeel.textColourOn(PanelTexture::Dark)},
                        {"Current", current, Palette::accentAmber},
                        {"Next", next, Palette::targetGreen}};

    for (const auto& column : columns)
    {
        auto cell = names.removeFromLeft(columnWidth);
        g.setFont(juce::Font(juce::FontOptions(kCaptionFontHeight)));
        g.setColour(lookAndFeel.textColourOn(PanelTexture::Dark));
        g.drawText(column.caption, cell.removeFromLeft(kCaptionWidth).withTrimmedLeft(kProgressInset),
                   juce::Justification::centredLeft);
        g.setFont(juce::Font(juce::FontOptions(kNameFontHeight, juce::Font::bold)));
        g.setColour(column.colour);
        g.drawText(column.name, cell, juce::Justification::centredLeft);
    }

    const auto bar = progressArea();
    g.setColour(Palette::well);
    g.fillRect(bar);
    g.setColour(Palette::accentAmber);
    g.fillRect(bar.withWidth(progressWidth()));
}
}
