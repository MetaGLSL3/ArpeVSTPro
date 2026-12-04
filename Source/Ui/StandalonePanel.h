#pragma once

#include <array>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Parts/PartId.h"

namespace arpe
{
class PluginProcessor;
class MetalLookAndFeel;

class StandaloneRow final : public juce::Component
{
public:
    static constexpr int kHeight = 30;

    StandaloneRow(PluginProcessor& processor, PartId part);

    void resized() override;
    void refresh();
    void refreshDevices();

    static juce::String slotId(PartId part);
    static juce::String deviceId(PartId part);

private:
    void deviceChosen();
    void showSlotMenu();
    void loadInstrument(int index);

    PluginProcessor& owner;
    PartId part;
    juce::Label name;
    juce::ComboBox device;
    juce::TextButton slot;
    juce::Label status;
    juce::StringArray deviceIdentifiers;
};

class StandalonePanel final : public juce::Component, private juce::Timer
{
public:
    StandalonePanel(PluginProcessor& processor, MetalLookAndFeel& theme);
    ~StandalonePanel() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void startScan();

    PluginProcessor& owner;
    MetalLookAndFeel& lookAndFeel;
    std::array<std::unique_ptr<StandaloneRow>, kPartCount> rows;
    juce::TextButton scan;
    juce::Label scanStatus;
};
}
