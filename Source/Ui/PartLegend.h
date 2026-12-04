#pragma once

#include <array>
#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Parts/PartId.h"

namespace arpe
{
class MetalLookAndFeel;
class PluginProcessor;

struct LegendEntry
{
    juce::String part;
    juce::String instrument;
    bool enabled = false;

    friend bool operator==(const LegendEntry&, const LegendEntry&) = default;
};

using LegendEntries = std::array<LegendEntry, kPartCount>;

class PartLegend final : public juce::Component
{
public:
    static constexpr int kColumns = 3;

    explicit PartLegend(MetalLookAndFeel& theme);

    static LegendEntries describe(PluginProcessor& processor);
    void update(const LegendEntries& next);
    const LegendEntries& entries() const noexcept { return shown; }

    void paint(juce::Graphics& g) override;

private:
    MetalLookAndFeel& lookAndFeel;
    LegendEntries shown{};
};

class LevelMeter final : public juce::Component, private juce::Timer
{
public:
    static constexpr int kRefreshHz = 30;
    static constexpr float kDecayPerFrame = 0.85f;

    LevelMeter(juce::Colour colour, std::function<float()> source);
    ~LevelMeter() override;

    float level() const noexcept { return shownLevel; }
    void poll();

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    juce::Colour barColour;
    std::function<float()> read;
    float shownLevel = 0.0f;
};
}
