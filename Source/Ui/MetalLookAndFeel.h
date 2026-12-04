#pragma once

#include <array>
#include <atomic>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

namespace arpe
{
namespace Palette
{
inline const juce::Colour ink{0xff1c1e22};
inline const juce::Colour steelLight{0xffd9dde2};
inline const juce::Colour steelMid{0xff8d939b};
inline const juce::Colour well{0xff14161a};
inline const juce::Colour accentAmber{0xffffb347};
inline const juce::Colour arpCyan{0xff38d9ff};
inline const juce::Colour improvMagenta{0xffff4fa3};
inline const juce::Colour targetGreen{0xff7cffb2};
inline const std::array<juce::Colour, 6> parts{juce::Colour{0xffffb347}, juce::Colour{0xff38d9ff},
                                              juce::Colour{0xffff4fa3}, juce::Colour{0xff7cffb2},
                                              juce::Colour{0xffc58bff}, juce::Colour{0xffff7a5c}};
inline const std::array<juce::Colour, 8> voices{juce::Colour{0xffffb347}, juce::Colour{0xffffd966},
                                               juce::Colour{0xffb8f26b}, juce::Colour{0xff5fe3c0},
                                               juce::Colour{0xff5bc8ff}, juce::Colour{0xff8f9bff},
                                               juce::Colour{0xffc58bff}, juce::Colour{0xffff8a8a}};
}

enum class PanelTexture
{
    Panel,
    Dark,
    Header
};

enum class Icon
{
    Play,
    Stop,
    Dice,
    Lock,
    Info
};

class MetalAssets
{
public:
    static constexpr int kIconCount = 5;

    MetalAssets();

    const juce::Image& texture(PanelTexture texture) const noexcept;
    const juce::Drawable& knobCap() const noexcept { return *knobCapDrawable; }
    const juce::Drawable& screw() const noexcept { return *screwDrawable; }
    const juce::Drawable& logo() const noexcept { return *logoDrawable; }
    const juce::Drawable& icon(Icon icon) const noexcept;

    static int decodeCount() noexcept { return decodes.load(); }

private:
    static std::unique_ptr<juce::Drawable> decodeSvg(const char* data, int size);

    std::array<juce::Image, 3> textures;
    std::unique_ptr<juce::Drawable> knobCapDrawable;
    std::unique_ptr<juce::Drawable> screwDrawable;
    std::unique_ptr<juce::Drawable> logoDrawable;
    std::array<std::unique_ptr<juce::Drawable>, kIconCount> icons;

    inline static std::atomic<int> decodes{0};
};

class MetalLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    static constexpr float kRotaryTravelRadians = juce::MathConstants<float>::pi * 1.5f;
    static constexpr float kRotaryStartRadians = juce::MathConstants<float>::pi * 1.25f;
    static constexpr float kMinimumTextContrast = 4.5f;
    static constexpr float kPressedDarkness = 0.06f;

    MetalLookAndFeel();

    static void configureRotary(juce::Slider& slider);
    static float contrastRatio(juce::Colour first, juce::Colour second) noexcept;

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position, float startAngle,
                          float endAngle, juce::Slider& slider) override;
    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                      int buttonWidth, int buttonHeight, juce::ComboBox& box) override;
    void drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                              bool isHighlighted, bool isDown) override;
    void drawButtonText(juce::Graphics& g, juce::TextButton& button, bool isHighlighted, bool isDown) override;
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool isHighlighted, bool isDown) override;
    juce::Label* createSliderTextBox(juce::Slider& slider) override;

    void drawPanel(juce::Graphics& g, juce::Rectangle<int> bounds, PanelTexture texture, bool withScrews = true) const;
    void drawIcon(juce::Graphics& g, Icon icon, juce::Rectangle<float> bounds) const;
    void drawLogo(juce::Graphics& g, juce::Rectangle<float> bounds) const;
    juce::Colour textColourOn(PanelTexture texture) const noexcept;

    const MetalAssets& assets() const noexcept { return *sharedAssets; }

private:
    void drawPlate(juce::Graphics& g, juce::Rectangle<float> bounds, bool isHighlighted, bool isDown) const;
    static void drawBevel(juce::Graphics& g, juce::Rectangle<float> bounds, bool raised);

    juce::SharedResourcePointer<MetalAssets> sharedAssets;
};
}
