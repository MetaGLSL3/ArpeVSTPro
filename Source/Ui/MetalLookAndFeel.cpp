#include "Ui/MetalLookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "BinaryData.h"

namespace arpe
{
namespace
{
constexpr float kRotaryMargin = 2.0f;
constexpr float kArcThicknessRatio = 0.09f;
constexpr float kCapGapRatio = 0.05f;
constexpr float kPointerInnerRatio = 0.3f;
constexpr float kPointerOuterRatio = 0.82f;
constexpr float kPointerThickness = 2.5f;
constexpr float kHalf = 0.5f;
constexpr float kDiameterPerRadius = 2.0f;

constexpr float kCornerRadius = 3.0f;
constexpr float kPixel = 1.0f;
constexpr float kPressOffset = 1.0f;
constexpr float kLatchOutlineThickness = 2.0f;
constexpr float kChevronInsetRatio = 0.34f;
constexpr float kChevronThickness = 2.0f;

constexpr float kBevelHighlightAlpha = 0.45f;
constexpr float kBevelShadowAlpha = 0.5f;
constexpr float kRecessShadowAlpha = 0.6f;
constexpr float kRecessHighlightAlpha = 0.25f;
constexpr float kPlateOutlineAlpha = 0.6f;
constexpr float kHighlightBrightness = 0.08f;

constexpr float kLedDiameterRatio = 0.36f;
constexpr float kLedGlowScale = 1.8f;
constexpr float kLedGlowAlpha = 0.35f;
constexpr float kLedMarginRatio = 0.35f;
constexpr float kToggleFontRatio = 0.45f;

constexpr float kPanelHighlightAlpha = 0.35f;
constexpr float kPanelShadowAlpha = 0.5f;
constexpr int kScrewSize = 12;
constexpr int kScrewInset = 5;
constexpr int kScrewCorners = 4;
constexpr float kFullOpacity = 1.0f;

constexpr float kLinearThreshold = 0.03928f;
constexpr float kLinearDivisor = 12.92f;
constexpr float kGammaOffset = 0.055f;
constexpr float kGammaScale = 1.055f;
constexpr float kGamma = 2.4f;
constexpr float kRedWeight = 0.2126f;
constexpr float kGreenWeight = 0.7152f;
constexpr float kBlueWeight = 0.0722f;
constexpr float kLuminanceFlare = 0.05f;

float linearChannel(float value) noexcept
{
    return value <= kLinearThreshold ? value / kLinearDivisor : std::pow((value + kGammaOffset) / kGammaScale, kGamma);
}

float relativeLuminance(juce::Colour colour) noexcept
{
    return kRedWeight * linearChannel(colour.getFloatRed()) + kGreenWeight * linearChannel(colour.getFloatGreen()) +
           kBlueWeight * linearChannel(colour.getFloatBlue());
}

std::size_t indexOf(PanelTexture texture) noexcept
{
    return static_cast<std::size_t>(texture);
}
}

MetalAssets::MetalAssets()
{
    ++decodes;
    textures[indexOf(PanelTexture::Panel)] =
        juce::ImageCache::getFromMemory(ArpeAssets::metal_panel_png, ArpeAssets::metal_panel_pngSize);
    textures[indexOf(PanelTexture::Dark)] =
        juce::ImageCache::getFromMemory(ArpeAssets::metal_dark_png, ArpeAssets::metal_dark_pngSize);
    textures[indexOf(PanelTexture::Header)] =
        juce::ImageCache::getFromMemory(ArpeAssets::metal_header_png, ArpeAssets::metal_header_pngSize);

    knobCapDrawable = decodeSvg(ArpeAssets::knob_cap_svg, ArpeAssets::knob_cap_svgSize);
    screwDrawable = decodeSvg(ArpeAssets::screw_svg, ArpeAssets::screw_svgSize);
    logoDrawable = decodeSvg(ArpeAssets::logo_svg, ArpeAssets::logo_svgSize);
    icons[static_cast<std::size_t>(Icon::Play)] = decodeSvg(ArpeAssets::icon_play_svg, ArpeAssets::icon_play_svgSize);
    icons[static_cast<std::size_t>(Icon::Stop)] = decodeSvg(ArpeAssets::icon_stop_svg, ArpeAssets::icon_stop_svgSize);
    icons[static_cast<std::size_t>(Icon::Dice)] = decodeSvg(ArpeAssets::icon_dice_svg, ArpeAssets::icon_dice_svgSize);
    icons[static_cast<std::size_t>(Icon::Lock)] = decodeSvg(ArpeAssets::icon_lock_svg, ArpeAssets::icon_lock_svgSize);
    icons[static_cast<std::size_t>(Icon::Info)] = decodeSvg(ArpeAssets::icon_info_svg, ArpeAssets::icon_info_svgSize);
}

std::unique_ptr<juce::Drawable> MetalAssets::decodeSvg(const char* data, int size)
{
    auto drawable = juce::Drawable::createFromImageData(data, static_cast<std::size_t>(size));
    jassert(drawable != nullptr);
    return drawable;
}

const juce::Image& MetalAssets::texture(PanelTexture texture) const noexcept
{
    return textures[indexOf(texture)];
}

const juce::Drawable& MetalAssets::icon(Icon icon) const noexcept
{
    return *icons[static_cast<std::size_t>(icon)];
}

MetalLookAndFeel::MetalLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, Palette::ink);
    setColour(juce::Label::textColourId, Palette::ink);
    setColour(juce::ComboBox::textColourId, Palette::steelLight);
    setColour(juce::ComboBox::backgroundColourId, Palette::well);
    setColour(juce::ComboBox::outlineColourId, Palette::ink);
    setColour(juce::ComboBox::arrowColourId, Palette::accentAmber);
    setColour(juce::PopupMenu::backgroundColourId, Palette::well);
    setColour(juce::PopupMenu::textColourId, Palette::steelLight);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, Palette::accentAmber);
    setColour(juce::PopupMenu::highlightedTextColourId, Palette::ink);
    setColour(juce::TextButton::buttonColourId, Palette::steelLight);
    setColour(juce::TextButton::buttonOnColourId, Palette::steelLight);
    setColour(juce::TextButton::textColourOffId, Palette::ink);
    setColour(juce::TextButton::textColourOnId, Palette::ink);
    setColour(juce::ToggleButton::textColourId, Palette::ink);
    setColour(juce::ToggleButton::tickColourId, Palette::accentAmber);
    setColour(juce::Slider::rotarySliderFillColourId, Palette::accentAmber);
    setColour(juce::Slider::rotarySliderOutlineColourId, Palette::well);
    setColour(juce::Slider::thumbColourId, Palette::accentAmber);
    setColour(juce::Slider::textBoxTextColourId, Palette::steelLight);
    setColour(juce::Slider::textBoxBackgroundColourId, Palette::well);
    setColour(juce::Slider::textBoxOutlineColourId, Palette::ink);
    setColour(juce::TextEditor::backgroundColourId, Palette::well);
    setColour(juce::TextEditor::textColourId, Palette::steelLight);
    setColour(juce::TextEditor::highlightColourId, Palette::accentAmber);
    setColour(juce::TextEditor::highlightedTextColourId, Palette::ink);
    setColour(juce::TextEditor::outlineColourId, Palette::ink);
    setColour(juce::TextEditor::focusedOutlineColourId, Palette::accentAmber);
    setColour(juce::CaretComponent::caretColourId, Palette::accentAmber);
    setColour(juce::TabbedButtonBar::tabTextColourId, Palette::ink);
    setColour(juce::TabbedButtonBar::frontTextColourId, Palette::ink);
    setColour(juce::TabbedComponent::backgroundColourId, Palette::well);
    setColour(juce::TooltipWindow::backgroundColourId, Palette::well);
    setColour(juce::TooltipWindow::textColourId, Palette::steelLight);
    setColour(juce::TooltipWindow::outlineColourId, Palette::accentAmber);
    setColour(juce::ScrollBar::thumbColourId, Palette::steelMid);
}

void MetalLookAndFeel::configureRotary(juce::Slider& slider)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters(kRotaryStartRadians, kRotaryStartRadians + kRotaryTravelRadians, true);
}

float MetalLookAndFeel::contrastRatio(juce::Colour first, juce::Colour second) noexcept
{
    const float a = relativeLuminance(first);
    const float b = relativeLuminance(second);
    return (std::max(a, b) + kLuminanceFlare) / (std::min(a, b) + kLuminanceFlare);
}

juce::Colour MetalLookAndFeel::textColourOn(PanelTexture texture) const noexcept
{
    return texture == PanelTexture::Dark ? Palette::steelLight : Palette::ink;
}

void MetalLookAndFeel::drawBevel(juce::Graphics& g, juce::Rectangle<float> bounds, bool raised)
{
    const auto lit = raised ? juce::Colours::white.withAlpha(kBevelHighlightAlpha)
                            : juce::Colours::black.withAlpha(kRecessShadowAlpha);
    const auto shaded = raised ? juce::Colours::black.withAlpha(kBevelShadowAlpha)
                               : juce::Colours::white.withAlpha(kRecessHighlightAlpha);

    g.setColour(lit);
    g.fillRect(bounds.withHeight(kPixel));
    g.fillRect(bounds.withWidth(kPixel));
    g.setColour(shaded);
    g.fillRect(bounds.withTop(bounds.getBottom() - kPixel));
    g.fillRect(bounds.withLeft(bounds.getRight() - kPixel));
}

void MetalLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float position,
                                        float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(kRotaryMargin);
    const float radius = std::min(area.getWidth(), area.getHeight()) * kHalf;
    const auto centre = area.getCentre();
    const float thickness = radius * kArcThicknessRatio * kDiameterPerRadius;
    const float arcRadius = radius - thickness * kHalf;
    const float angle = startAngle + position * (endAngle - startAngle);
    const juce::PathStrokeType stroke{thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded};

    juce::Path track;
    track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour(findColour(juce::Slider::rotarySliderOutlineColourId));
    g.strokePath(track, stroke);

    juce::Path value;
    value.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
    g.setColour(slider.isEnabled() ? findColour(juce::Slider::rotarySliderFillColourId) : Palette::steelMid);
    g.strokePath(value, stroke);

    const float capRadius = radius - thickness - radius * kCapGapRatio;
    const auto capBounds = juce::Rectangle<float>(capRadius * kDiameterPerRadius, capRadius * kDiameterPerRadius).withCentre(centre);
    assets().knobCap().drawWithin(g, capBounds, juce::RectanglePlacement::centred, kFullOpacity);

    const auto inner = centre.getPointOnCircumference(capRadius * kPointerInnerRatio, angle);
    const auto outer = centre.getPointOnCircumference(capRadius * kPointerOuterRatio, angle);
    g.setColour(Palette::ink);
    g.drawLine({inner, outer}, kPointerThickness);
}

void MetalLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool, int buttonX, int buttonY,
                                    int buttonWidth, int buttonHeight, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<int>(width, height).toFloat();
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, kCornerRadius);
    drawBevel(g, bounds, false);

    const auto arrowZone = juce::Rectangle<int>(buttonX, buttonY, buttonWidth, buttonHeight)
                               .toFloat()
                               .reduced(static_cast<float>(buttonWidth) * kChevronInsetRatio,
                                        static_cast<float>(buttonHeight) * kChevronInsetRatio);
    juce::Path chevron;
    chevron.startNewSubPath(arrowZone.getX(), arrowZone.getY());
    chevron.lineTo(arrowZone.getCentreX(), arrowZone.getBottom());
    chevron.lineTo(arrowZone.getRight(), arrowZone.getY());

    g.setColour(box.findColour(juce::ComboBox::arrowColourId).withAlpha(box.isEnabled() ? kFullOpacity : kHalf));
    g.strokePath(chevron, juce::PathStrokeType{kChevronThickness, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded});
}

void MetalLookAndFeel::drawPlate(juce::Graphics& g, juce::Rectangle<float> bounds, bool isHighlighted,
                                 bool isDown) const
{
    const auto plate = isDown ? bounds.translated(kPressOffset, kPressOffset) : bounds;
    auto top = Palette::steelLight;
    auto bottom = Palette::steelMid;
    if (isHighlighted)
    {
        top = top.brighter(kHighlightBrightness);
        bottom = bottom.brighter(kHighlightBrightness);
    }
    if (isDown)
    {
        top = top.darker(kPressedDarkness);
        bottom = bottom.darker(kPressedDarkness);
    }

    g.setGradientFill(juce::ColourGradient::vertical(top, plate.getY(), bottom, plate.getBottom()));
    g.fillRoundedRectangle(plate, kCornerRadius);
    drawBevel(g, plate.reduced(kPixel), !isDown);
    g.setColour(Palette::ink.withAlpha(kPlateOutlineAlpha));
    g.drawRoundedRectangle(plate.reduced(kHalf), kCornerRadius, kPixel);
}

void MetalLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                            bool isHighlighted, bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat().withTrimmedRight(kPressOffset).withTrimmedBottom(kPressOffset);
    const bool latched = button.getClickingTogglesState() && button.getToggleState();
    drawPlate(g, bounds, isHighlighted, isDown || latched);
    if (latched)
    {
        g.setColour(Palette::accentAmber);
        g.drawRoundedRectangle(bounds.translated(kPressOffset, kPressOffset).reduced(kPixel), kCornerRadius,
                               kLatchOutlineThickness);
    }
}

void MetalLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool isDown)
{
    const bool latched = button.getClickingTogglesState() && button.getToggleState();
    const auto offset = isDown || latched ? static_cast<int>(kPressOffset) : 0;
    const auto colourId = button.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId;

    g.setFont(getTextButtonFont(button, button.getHeight()));
    g.setColour(button.findColour(colourId).withMultipliedAlpha(button.isEnabled() ? kFullOpacity : kHalf));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().translated(offset, offset),
                     juce::Justification::centred, 1);
}

void MetalLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool isHighlighted,
                                        bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat().withTrimmedRight(kPressOffset).withTrimmedBottom(kPressOffset);
    drawPlate(g, bounds, isHighlighted, isDown);

    const auto plate = isDown ? bounds.translated(kPressOffset, kPressOffset) : bounds;
    const float diameter = plate.getHeight() * kLedDiameterRatio;
    const float margin = plate.getHeight() * kLedMarginRatio;
    const auto led = juce::Rectangle<float>(diameter, diameter)
                         .withCentre({plate.getX() + margin + diameter * kHalf, plate.getCentreY()});

    if (button.getToggleState())
    {
        const auto lit = button.findColour(juce::ToggleButton::tickColourId);
        g.setColour(lit.withAlpha(kLedGlowAlpha));
        g.fillEllipse(led.withSizeKeepingCentre(diameter * kLedGlowScale, diameter * kLedGlowScale));
        g.setColour(lit);
    }
    else
    {
        g.setColour(Palette::well);
    }
    g.fillEllipse(led);
    g.setColour(Palette::ink);
    g.drawEllipse(led, kPixel);

    const auto textArea = plate.withLeft(led.getRight() + margin * kHalf);
    g.setFont(juce::Font(juce::FontOptions(plate.getHeight() * kToggleFontRatio)));
    g.setColour(button.findColour(juce::ToggleButton::textColourId).withMultipliedAlpha(button.isEnabled() ? kFullOpacity : kHalf));
    g.drawFittedText(button.getButtonText(), textArea.toNearestInt(), juce::Justification::centredLeft, 1);
}

juce::Label* MetalLookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
    if (slider.getSliderStyle() == juce::Slider::LinearBar)
        return label;

    label->setColour(juce::Label::backgroundColourId, slider.findColour(juce::Slider::textBoxBackgroundColourId));
    label->setColour(juce::Label::textColourId, slider.findColour(juce::Slider::textBoxTextColourId));
    label->setColour(juce::Label::outlineColourId, slider.findColour(juce::Slider::textBoxOutlineColourId));
    return label;
}

void MetalLookAndFeel::drawPanel(juce::Graphics& g, juce::Rectangle<int> bounds, PanelTexture texture,
                                 bool withScrews) const
{
    g.setTiledImageFill(assets().texture(texture), bounds.getX(), bounds.getY(), kFullOpacity);
    g.fillRect(bounds);

    const auto area = bounds.toFloat();
    g.setColour(juce::Colours::white.withAlpha(kPanelHighlightAlpha));
    g.fillRect(area.withHeight(kPixel));
    g.fillRect(area.withWidth(kPixel));
    g.setColour(juce::Colours::black.withAlpha(kPanelShadowAlpha));
    g.fillRect(area.withTop(area.getBottom() - kPixel));
    g.fillRect(area.withLeft(area.getRight() - kPixel));

    const int screwSpan = kScrewSize + 2 * kScrewInset;
    if (!withScrews || bounds.getWidth() < 2 * screwSpan || bounds.getHeight() < 2 * screwSpan)
        return;

    const auto inner = bounds.reduced(kScrewInset);
    const juce::Point<int> corners[kScrewCorners]{inner.getTopLeft(),
                                                  inner.getTopRight().translated(-kScrewSize, 0),
                                                  inner.getBottomLeft().translated(0, -kScrewSize),
                                                  inner.getBottomRight().translated(-kScrewSize, -kScrewSize)};
    for (const auto& corner : corners)
        assets().screw().drawWithin(g, juce::Rectangle<int>(corner.x, corner.y, kScrewSize, kScrewSize).toFloat(),
                                    juce::RectanglePlacement::centred, kFullOpacity);
}

void MetalLookAndFeel::drawIcon(juce::Graphics& g, Icon icon, juce::Rectangle<float> bounds) const
{
    assets().icon(icon).drawWithin(g, bounds, juce::RectanglePlacement::centred, kFullOpacity);
}

void MetalLookAndFeel::drawLogo(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    assets().logo().drawWithin(g, bounds, juce::RectanglePlacement::centred, kFullOpacity);
}
}
