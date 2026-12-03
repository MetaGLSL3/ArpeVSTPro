#include "Ui/KeyboardRuler.h"

#include <algorithm>

#include "Ui/MetalLookAndFeel.h"
#include "Ui/ParameterControl.h"

namespace arpe
{
namespace
{
constexpr int kNotesPerOctave = 12;
constexpr int kPitchClassC = 0;
constexpr std::uint16_t kBlackKeyMask = 0b010101001010;
constexpr float kBlackKeyWidthRatio = 0.62f;
constexpr float kLabelFontRatio = 0.9f;
constexpr float kMaximumLabelFont = 11.0f;
constexpr float kLineThickness = 1.0f;
constexpr float kLitAlpha = 0.85f;
constexpr int kLabelInset = 3;
constexpr int kHighestMidiNote = 127;

bool isBlack(int note) noexcept
{
    return ((kBlackKeyMask >> (note % kNotesPerOctave)) & 1) != 0;
}
}

PitchAxis PitchAxis::fromRanges(int voiceLow, int voiceHigh, int melodyLow, int melodyHigh) noexcept
{
    const int low = std::clamp(std::min(voiceLow, melodyLow) - kMargin, 0, kHighestMidiNote);
    const int high = std::clamp(std::max(voiceHigh, melodyHigh) + kMargin, low, kHighestMidiNote);
    return {low, high};
}

float PitchAxis::rowHeight(float height) const noexcept
{
    return height / static_cast<float>(high - low + 1);
}

float PitchAxis::noteTop(int note, float height) const noexcept
{
    return static_cast<float>(high - note) * rowHeight(height);
}

KeyboardRuler::KeyboardRuler(MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    setTitle("Keyboard ruler");
    setDescription("Pitch axis of the visual canvas with the current chord tones lit");
}

void KeyboardRuler::update(const PitchAxis& newAxis, std::uint16_t newChordMask)
{
    if (newAxis == pitchAxis && newChordMask == litMask)
        return;
    pitchAxis = newAxis;
    litMask = newChordMask;
    repaint();
}

void KeyboardRuler::paint(juce::Graphics& g)
{
    const auto height = static_cast<float>(getHeight());
    const auto width = static_cast<float>(getWidth());
    const float row = pitchAxis.rowHeight(height);
    g.fillAll(Palette::well);

    for (int note = pitchAxis.low; note <= pitchAxis.high; ++note)
    {
        const bool black = isBlack(note);
        const bool lit = ((litMask >> (note % kNotesPerOctave)) & 1) != 0;
        const auto key = juce::Rectangle<float>(0.0f, pitchAxis.noteTop(note, height), black ? width * kBlackKeyWidthRatio : width, row);

        g.setColour(black ? Palette::ink : Palette::steelLight);
        g.fillRect(key);
        if (lit)
        {
            g.setColour(Palette::accentAmber.withAlpha(kLitAlpha));
            g.fillRect(key);
        }
        g.setColour(Palette::steelMid);
        g.drawLine(0.0f, key.getBottom(), width, key.getBottom(), kLineThickness);

        if (note % kNotesPerOctave == kPitchClassC)
        {
            g.setColour(Palette::ink);
            g.setFont(juce::Font(juce::FontOptions(std::min(row * kLabelFontRatio, kMaximumLabelFont))));
            g.drawText(noteName(note), key.toNearestInt().withTrimmedRight(kLabelInset),
                       juce::Justification::centredRight);
        }
    }
}
}
