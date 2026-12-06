#include "Ui/PartLegend.h"

#include <algorithm>

#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr std::array<const char*, kPartCount> kPartNames{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
constexpr int kRows = 2;
constexpr int kPadding = 4;
constexpr int kSwatchSize = 10;
constexpr int kSwatchGap = 5;
constexpr int kMeterSegments = 12;
constexpr float kFontHeight = 12.0f;
constexpr float kDisabledAlpha = 0.35f;
constexpr float kSwatchCorner = 2.0f;
constexpr float kMeterCorner = 2.0f;
constexpr float kMeterTrackAlpha = 0.25f;
constexpr int kNameLength = 32;

juce::String instrumentOf(PluginProcessor& processor, PartId part, bool internalSound)
{
    if (auto* rack = processor.hostedInstruments())
    {
        const auto view = rack->view(part);
        if (view.loaded)
            return view.name;
    }
    auto& state = processor.parameters();
    if (internalSound)
        if (auto* instrument = state.getParameter(ParameterIds::part(part, PartField::Instrument)))
            return instrument->getCurrentValueAsText();
    if (auto* channel = state.getParameter(ParameterIds::part(part, PartField::Channel)))
        return "MIDI ch " + channel->getCurrentValueAsText();
    return {};
}
}

PartLegend::PartLegend(MetalLookAndFeel& theme) : lookAndFeel(theme)
{
    setTitle("Part legend");
    setDescription("Colour, name and instrument of every part");
}

LegendEntries PartLegend::describe(PluginProcessor& processor)
{
    const auto settings = processor.currentSettings();
    LegendEntries entries{};
    for (int index = 0; index < kPartCount; ++index)
    {
        const auto part = static_cast<PartId>(index);
        auto& entry = entries[static_cast<std::size_t>(index)];
        entry.part = kPartNames[static_cast<std::size_t>(index)];
        entry.enabled = settings.parts[indexOf(part)].enabled;
        entry.instrument = instrumentOf(processor, part, settings.sound.enabled);
    }
    return entries;
}

void PartLegend::update(const LegendEntries& next)
{
    if (next == shown)
        return;
    shown = next;
    repaint();
}

void PartLegend::paint(juce::Graphics& g)
{
    lookAndFeel.drawPanel(g, getLocalBounds(), PanelTexture::Dark, false);
    const auto area = getLocalBounds().reduced(kPadding);
    const int cellWidth = area.getWidth() / kColumns;
    const int cellHeight = area.getHeight() / kRows;
    g.setFont(juce::Font(juce::FontOptions(kFontHeight)));
    for (int index = 0; index < kPartCount; ++index)
    {
        const auto& entry = shown[static_cast<std::size_t>(index)];
        auto cell = juce::Rectangle<int>(area.getX() + (index % kColumns) * cellWidth,
                                         area.getY() + (index / kColumns) * cellHeight, cellWidth, cellHeight);
        const float alpha = entry.enabled ? 1.0f : kDisabledAlpha;
        g.setColour(Palette::parts[static_cast<std::size_t>(index)].withAlpha(alpha));
        g.fillRoundedRectangle(cell.removeFromLeft(kSwatchSize)
                                   .withSizeKeepingCentre(kSwatchSize, kSwatchSize)
                                   .toFloat(),
                               kSwatchCorner);
        cell.removeFromLeft(kSwatchGap);
        g.setColour(lookAndFeel.textColourOn(PanelTexture::Dark).withAlpha(alpha));
        g.drawFittedText(entry.part + "  " + entry.instrument.substring(0, kNameLength), cell,
                         juce::Justification::centredLeft, 1);
    }
}

LevelMeter::LevelMeter(juce::Colour colour, std::function<float()> source)
    : barColour(colour), read(std::move(source))
{
    setTitle("Level meter");
    setInterceptsMouseClicks(false, false);
    startTimerHz(kRefreshHz);
}

LevelMeter::~LevelMeter()
{
    stopTimer();
}

void LevelMeter::poll()
{
    const float incoming = read ? std::clamp(read(), 0.0f, 1.0f) : 0.0f;
    const float next = std::max(incoming, shownLevel * kDecayPerFrame);
    if (next == shownLevel)
        return;
    shownLevel = next;
    repaint();
}

void LevelMeter::timerCallback()
{
    poll();
}

void LevelMeter::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(barColour.withAlpha(kMeterTrackAlpha));
    g.fillRoundedRectangle(bounds, kMeterCorner);
    g.setColour(barColour);
    if (bounds.getHeight() > bounds.getWidth())
    {
        const float fillHeight = bounds.getHeight() * shownLevel;
        g.fillRoundedRectangle(bounds.withY(bounds.getBottom() - fillHeight).withHeight(fillHeight), kMeterCorner);
        g.setColour(Palette::ink.withAlpha(0.65f));
        for (int segment = 1; segment < kMeterSegments; ++segment)
        {
            const float y = bounds.getBottom() -
                            bounds.getHeight() * static_cast<float>(segment) / static_cast<float>(kMeterSegments);
            g.drawLine(bounds.getX(), y, bounds.getRight(), y, 1.0f);
        }
    }
    else
    {
        g.fillRoundedRectangle(bounds.withWidth(bounds.getWidth() * shownLevel), kMeterCorner);
    }
}
}
