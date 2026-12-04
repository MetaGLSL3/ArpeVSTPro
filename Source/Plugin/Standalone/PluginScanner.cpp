#include "Plugin/Standalone/PluginScanner.h"

namespace arpe
{
namespace
{
const juce::String kThreadName{"Plug-in Scanner"};
const juce::String kCompanyFolder{"MetaGLSL"};
const juce::String kProductFolder{"ArpeVST Pro"};
const juce::String kPedalFile{"PluginScan.pedal"};
constexpr int kStopTimeoutMilliseconds = 10000;
constexpr bool kSearchRecursively = true;
constexpr bool kSkipKnownFiles = true;
}

const juce::String PluginScanner::settingsKey{"knownPlugins"};

PluginScanner::PluginScanner(juce::AudioPluginFormatManager& formats, juce::PropertySet* settings)
    : juce::Thread(kThreadName), formatManager(formats), store(settings)
{
    if (store == nullptr)
        return;
    if (const auto xml = store->getXmlValue(settingsKey))
        known.recreateFromXml(*xml);
}

PluginScanner::~PluginScanner()
{
    stopThread(kStopTimeoutMilliseconds);
}

juce::File PluginScanner::deadMansPedal()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile(kCompanyFolder)
        .getChildFile(kProductFolder)
        .getChildFile(kPedalFile);
}

void PluginScanner::start(std::function<void()> onFinished)
{
    if (isThreadRunning())
        return;
    finished = std::move(onFinished);
    deadMansPedal().getParentDirectory().createDirectory();
    startThread(juce::Thread::Priority::background);
}

juce::Array<juce::PluginDescription> PluginScanner::instruments() const
{
    juce::Array<juce::PluginDescription> result;
    for (const auto& type : known.getTypes())
        if (type.isInstrument)
            result.add(type);
    return result;
}

void PluginScanner::run()
{
    for (int index = 0; index < formatManager.getNumFormats() && !threadShouldExit(); ++index)
    {
        auto& format = *formatManager.getFormat(index);
        juce::PluginDirectoryScanner scanner(known, format, format.getDefaultLocationsToSearch(), kSearchRecursively,
                                             deadMansPedal());
        juce::String current;
        while (!threadShouldExit() && scanner.scanNextFile(kSkipKnownFiles, current))
        {
        }
    }
    juce::MessageManager::callAsync([this, guard = std::weak_ptr<int>(lifetime)] {
        if (guard.expired())
            return;
        saveResults();
        if (finished)
            finished();
    });
}

void PluginScanner::saveResults()
{
    if (store == nullptr)
        return;
    if (const auto xml = known.createXml())
        store->setValue(settingsKey, xml.get());
}
}
