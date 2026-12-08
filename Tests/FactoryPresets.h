#pragma once

#include <juce_core/juce_core.h>

#include "Plugin/StateMigration.h"
#include "Plugin/StateSerializer.h"

namespace arpetest
{
inline const juce::StringArray& legacyPresetNames()
{
    static const juce::StringArray names{"Ambient Drift",        "Baroque Sequence",       "Bossa Evening",
                                         "Chorale Eight Voices", "Cinematic Rise",         "Dark Minor",
                                         "Dorian Groove",        "Funk Sixteenths",        "Gospel Turnaround",
                                         "Jazz ii-V-I",          "Live Chord Arpeggiator", "Live Jam Companion",
                                         "Lo-Fi Study",          "Lydian Dream",           "Minor Blues",
                                         "Neo Soul Haze",        "Pop Anthem",             "Ratchet Machine",
                                         "Three Tonic Cycles",   "Trance Gate"};
    return names;
}

inline juce::Array<juce::File> factoryPresetFiles()
{
    auto files = juce::File{ARPE_PRESET_DIR}.findChildFiles(juce::File::findFiles, false,
                                                            "*" + arpe::StateSerializer::presetExtension);
    files.sort();
    return files;
}

inline juce::Array<juce::File> releaseTwoPresetFiles()
{
    auto files = juce::File{ARPE_RELEASE_TWO_PRESET_DIR}.findChildFiles(juce::File::findFiles, false,
                                                                        "*" + arpe::StateSerializer::presetExtension);
    files.sort();
    return files;
}

inline juce::File schemaTwoPresetFile()
{
    for (const auto& file : releaseTwoPresetFiles())
    {
        const auto xml = juce::XmlDocument::parse(file);
        if (xml != nullptr && xml->getIntAttribute("schema") == arpe::StateMigration::kSecondSchema)
            return file;
    }
    return {};
}

inline bool isLegacyPreset(const juce::File& file)
{
    return legacyPresetNames().contains(file.getFileNameWithoutExtension());
}
}
