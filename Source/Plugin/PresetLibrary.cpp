#include "Plugin/PresetLibrary.h"

#include <algorithm>

namespace arpe
{
namespace
{
bool contains(const juce::String& haystack, const juce::String& needle)
{
    return haystack.containsIgnoreCase(needle);
}

bool matchesText(const PresetInfo& preset, const juce::String& text)
{
    if (text.isEmpty())
        return true;
    const auto& metadata = preset.metadata;
    return contains(preset.name, text) || contains(metadata.description, text) || contains(metadata.author, text) ||
           contains(metadata.category, text) || contains(metadata.tags.joinIntoString(" "), text);
}

bool matchesSource(const PresetInfo& preset, PresetSource source)
{
    switch (source)
    {
    case PresetSource::Factory:
        return preset.factory;
    case PresetSource::User:
        return !preset.factory;
    case PresetSource::All:
        break;
    }
    return true;
}
}

const juce::StringArray& PresetLibrary::categories()
{
    static const juce::StringArray names{"Jazz",      "Blues",   "Latin",     "Pop", "Electronic",
                                         "Cinematic", "Ambient", "Classical", "Live", "Songs"};
    return names;
}

PresetLibrary::PresetLibrary(juce::File factoryFolder, juce::File userFolder)
    : factory(std::move(factoryFolder)), user(std::move(userFolder))
{
}

void PresetLibrary::scan()
{
    entries.clear();
    scanFolder(factory, true);
    if (user != factory)
        scanFolder(user, false);
}

bool PresetLibrary::isFactoryCopy(const juce::File& file) const
{
    const auto original = factory.getChildFile(file.getFileName());
    return original.existsAsFile() && original.hasIdenticalContentTo(file);
}

void PresetLibrary::scanFolder(const juce::File& folder, bool isFactory)
{
    if (!folder.isDirectory())
        return;
    auto files = folder.findChildFiles(juce::File::findFiles, false, "*" + StateSerializer::presetExtension);
    files.sort();
    for (const auto& file : files)
    {
        if (!isFactory && isFactoryCopy(file))
            continue;
        const auto xml = juce::XmlDocument::parse(file);
        if (xml == nullptr)
            continue;
        entries.push_back({file, file.getFileNameWithoutExtension(), StateSerializer::readMetadata(*xml), isFactory});
    }
}

std::vector<PresetInfo> PresetLibrary::filter(const PresetQuery& query, const juce::StringArray& favourites) const
{
    std::vector<PresetInfo> found;
    for (const auto& preset : entries)
    {
        const bool keep = matchesSource(preset, query.source) && matchesText(preset, query.text.trim()) &&
                          (query.category.isEmpty() || preset.metadata.category == query.category) &&
                          (query.tag.isEmpty() || preset.metadata.tags.contains(query.tag, true)) &&
                          (!query.favouritesOnly || favourites.contains(preset.name));
        if (keep)
            found.push_back(preset);
    }
    return found;
}

juce::StringArray PresetLibrary::tags() const
{
    juce::StringArray all;
    for (const auto& preset : entries)
        all.addArray(preset.metadata.tags);
    all.removeDuplicates(true);
    all.sortNatural();
    return all;
}

std::optional<PresetInfo> PresetLibrary::neighbour(const juce::File& current, int step) const
{
    if (entries.empty())
        return std::nullopt;
    const auto found = std::find_if(entries.begin(), entries.end(),
                                    [&current](const PresetInfo& preset) { return preset.file == current; });
    const auto count = static_cast<int>(entries.size());
    if (found == entries.end())
        return entries[static_cast<std::size_t>(step >= 0 ? 0 : count - 1)];
    const auto index = static_cast<int>(std::distance(entries.begin(), found));
    return entries[static_cast<std::size_t>(((index + step) % count + count) % count)];
}
}
