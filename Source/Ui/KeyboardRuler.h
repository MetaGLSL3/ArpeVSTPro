#pragma once

#include <cstdint>

#include <juce_gui_basics/juce_gui_basics.h>

namespace arpe
{
class MetalLookAndFeel;

struct PitchAxis
{
    static constexpr int kMargin = 2;
    static constexpr int kHighestNote = 127;

    int low = 0;
    int high = kHighestNote;

    static PitchAxis fromRanges(int voiceLow, int voiceHigh, int melodyLow, int melodyHigh) noexcept;
    float noteTop(int note, float height) const noexcept;
    float rowHeight(float height) const noexcept;

    friend bool operator==(const PitchAxis&, const PitchAxis&) = default;
};

class KeyboardRuler final : public juce::Component
{
public:
    explicit KeyboardRuler(MetalLookAndFeel& theme);

    void update(const PitchAxis& newAxis, std::uint16_t newChordMask);
    void paint(juce::Graphics& g) override;

    const PitchAxis& axis() const noexcept { return pitchAxis; }
    std::uint16_t chordMask() const noexcept { return litMask; }

private:
    MetalLookAndFeel& lookAndFeel;
    PitchAxis pitchAxis;
    std::uint16_t litMask = 0;
};
}
