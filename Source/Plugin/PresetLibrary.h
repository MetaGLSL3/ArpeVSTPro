#pragma once

#include <optional>
#include <vector>

#include <juce_core/juce_core.h>

#include "Plugin/StateSerializer.h"

namespace arpe
{
enum class PresetSource
{
    All,
    Factory,
    User
};

struct PresetInfo
{
    juce::File file;
    juce::String name;
    PresetMetadata metadata;
    bool factory = false;
};

struct PresetQuery
{
    juce::String text;
    juce::String category;
    juce::String tag;
    PresetSource source = PresetSource::All;
    bool favouritesOnly = false;
};

class PresetLibrary
{
public:
    static const juce::StringArray& categories();

    PresetLibrary(juce::File factoryFolder, juce::File userFolder);

    void scan();
    const std::vector<PresetInfo>& presets() const noexcept { return entries; }
    std::vector<PresetInfo> filter(const PresetQuery& query, const juce::StringArray& favourites) const;
    juce::StringArray tags() const;
    std::optional<PresetInfo> neighbour(const juce::File& current, int step) const;
    const juce::File& factoryFolder() const noexcept { return factory; }
    const juce::File& userFolder() const noexcept { return user; }

private:
    void scanFolder(const juce::File& folder, bool isFactory);
    bool isFactoryCopy(const juce::File& file) const;

    juce::File factory;
    juce::File user;
    std::vector<PresetInfo> entries;
};
}
