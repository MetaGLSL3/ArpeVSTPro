#pragma once

#include <atomic>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

namespace arpe
{
class PluginScanner final : private juce::Thread
{
public:
    static const juce::String settingsKey;

    PluginScanner(juce::AudioPluginFormatManager& formats, juce::PropertySet* settings);
    ~PluginScanner() override;

    void start(std::function<void()> onFinished);
    bool scanning() const noexcept { return isThreadRunning(); }
    juce::Array<juce::PluginDescription> instruments() const;
    juce::KnownPluginList& list() noexcept { return known; }

    static juce::File deadMansPedal();

private:
    void run() override;
    void saveResults();

    juce::AudioPluginFormatManager& formatManager;
    juce::PropertySet* store;
    juce::KnownPluginList known;
    std::function<void()> finished;
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
};
}
