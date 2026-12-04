#include "Plugin/Standalone/HostedInstrumentRack.h"

#include <algorithm>
#include <cmath>

namespace arpe
{
namespace
{
const juce::Identifier kSlotType{"Slot"};
const juce::Identifier kPartProperty{"part"};
const juce::Identifier kDescriptionProperty{"description"};
const juce::Identifier kStateProperty{"state"};
const juce::Identifier kBypassProperty{"bypassed"};
constexpr int kRetireIntervalMilliseconds = 50;
constexpr int kStereoChannels = 2;
constexpr float kMonoMix = 0.5f;
constexpr int kMidiChannels = 16;
constexpr int kAllNotesOff = 123;
constexpr float kDecibelsPerDecade = 20.0f;
constexpr float kDecade = 10.0f;
constexpr int kEditorTitleBarButtons = juce::DocumentWindow::closeButton;

class EditorWindow final : public juce::DocumentWindow
{
public:
    EditorWindow(const juce::String& title, juce::AudioProcessorEditor* editor, std::function<void()> onClose)
        : juce::DocumentWindow(title, juce::Colours::black, kEditorTitleBarButtons), closeAction(std::move(onClose))
    {
        setUsingNativeTitleBar(true);
        setContentOwned(editor, true);
        setResizable(editor->isResizable(), false);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    void closeButtonPressed() override
    {
        if (closeAction)
            juce::MessageManager::callAsync(closeAction);
    }

private:
    std::function<void()> closeAction;
};

bool isEven(std::uint64_t value) noexcept
{
    return value % 2 == 0;
}
}

const juce::Identifier HostedInstrumentRack::sectionType{"HostedInstruments"};

HostedInstrumentRack::HostedInstrumentRack()
{
    formatManager.addFormat(std::make_unique<juce::VST3PluginFormat>());
}

HostedInstrumentRack::~HostedInstrumentRack()
{
    stopTimer();
    for (auto& editor : editors)
        editor.reset();
    for (auto& slot : active)
        slot.store(nullptr);
}

void HostedInstrumentRack::prepareHosted(Hosted& hosted) const
{
    auto& plugin = *hosted.plugin;
    plugin.enableAllBuses();
    plugin.prepareToPlay(sampleRate, blockSize);
    const int channels = std::max({plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels(), 1});
    hosted.audio.setSize(channels, blockSize);
    hosted.midi.ensureSize(static_cast<std::size_t>(blockSize) * sizeof(juce::MidiMessage));
}

void HostedInstrumentRack::prepare(double newSampleRate, int newBlockSize)
{
    const juce::ScopedLock lock(prepareLock);
    sampleRate = newSampleRate > 0.0 ? newSampleRate : sampleRate;
    blockSize = std::max(1, newBlockSize);
    for (auto& hosted : owned)
        if (hosted != nullptr)
            prepareHosted(*hosted);
}

void HostedInstrumentRack::publish(std::size_t part, std::unique_ptr<Hosted> hosted)
{
    editors[part].reset();
    active[part].store(hosted.get());
    const std::uint64_t seen = epoch.load();
    if (owned[part] != nullptr)
        retired.push_back({std::move(owned[part]), seen});
    owned[part] = std::move(hosted);
    retireUnused();
    if (!retired.empty())
        startTimer(kRetireIntervalMilliseconds);
}

void HostedInstrumentRack::retireUnused()
{
    const std::uint64_t now = epoch.load();
    retired.erase(std::remove_if(retired.begin(), retired.end(),
                                 [now](const Retired& entry) { return isEven(entry.epoch) || now != entry.epoch; }),
                  retired.end());
}

void HostedInstrumentRack::timerCallback()
{
    retireUnused();
    if (retired.empty())
        stopTimer();
}

bool HostedInstrumentRack::load(PartId part, const juce::PluginDescription& description)
{
    const std::size_t index = indexOf(part);
    juce::String error;
    auto hosted = std::make_unique<Hosted>();
    {
        const juce::ScopedLock lock(prepareLock);
        hosted->plugin = formatManager.createPluginInstance(description, sampleRate, blockSize, error);
        if (hosted->plugin != nullptr)
        {
            hosted->description = description;
            prepareHosted(*hosted);
        }
    }
    if (hosted->plugin == nullptr)
    {
        errors[index] = "Could not load " + description.name + ": " + (error.isNotEmpty() ? error : "unknown error");
        publish(index, nullptr);
        return false;
    }
    errors[index].clear();
    publish(index, std::move(hosted));
    return true;
}

void HostedInstrumentRack::remove(PartId part)
{
    const std::size_t index = indexOf(part);
    errors[index].clear();
    publish(index, nullptr);
}

void HostedInstrumentRack::setBypassed(PartId part, bool shouldBypass)
{
    if (auto* hosted = owned[indexOf(part)].get())
        hosted->bypassed.store(shouldBypass);
}

void HostedInstrumentRack::openEditor(PartId part)
{
    const std::size_t index = indexOf(part);
    auto* hosted = owned[index].get();
    if (hosted == nullptr || editors[index] != nullptr)
        return;
    auto* editor = hosted->plugin->createEditorAndMakeActive();
    if (editor == nullptr)
        return;
    editors[index] = std::make_unique<EditorWindow>(hosted->plugin->getName(), editor,
                                                    [this, part] { closeEditor(part); });
}

void HostedInstrumentRack::closeEditor(PartId part)
{
    editors[indexOf(part)].reset();
}

bool HostedInstrumentRack::editorOpen(PartId part) const noexcept
{
    return editors[indexOf(part)] != nullptr;
}

HostedSlotView HostedInstrumentRack::view(PartId part) const
{
    const std::size_t index = indexOf(part);
    HostedSlotView result;
    result.error = errors[index];
    if (const auto* hosted = owned[index].get())
    {
        result.loaded = true;
        result.bypassed = hosted->bypassed.load();
        result.name = hosted->plugin->getName();
    }
    return result;
}

juce::AudioPluginInstance* HostedInstrumentRack::instance(PartId part) const noexcept
{
    const auto* hosted = owned[indexOf(part)].get();
    return hosted != nullptr ? hosted->plugin.get() : nullptr;
}

juce::ValueTree HostedInstrumentRack::save() const
{
    juce::ValueTree section{sectionType};
    for (std::size_t index = 0; index < owned.size(); ++index)
    {
        const auto* hosted = owned[index].get();
        if (hosted == nullptr)
            continue;
        juce::MemoryBlock state;
        hosted->plugin->getStateInformation(state);
        juce::ValueTree slot{kSlotType};
        slot.setProperty(kPartProperty, static_cast<int>(index), nullptr);
        slot.setProperty(kDescriptionProperty, hosted->description.createXml()->toString(), nullptr);
        slot.setProperty(kStateProperty, state.toBase64Encoding(), nullptr);
        slot.setProperty(kBypassProperty, hosted->bypassed.load(), nullptr);
        section.appendChild(slot, nullptr);
    }
    return section;
}

void HostedInstrumentRack::restore(const juce::ValueTree& section)
{
    for (int part = 0; part < kPartCount; ++part)
        remove(static_cast<PartId>(part));
    for (const auto& slot : section)
    {
        if (!slot.hasType(kSlotType))
            continue;
        const int part = slot.getProperty(kPartProperty, -1);
        if (part < 0 || part >= kPartCount)
            continue;
        juce::PluginDescription description;
        const auto xml = juce::parseXML(slot.getProperty(kDescriptionProperty).toString());
        if (xml == nullptr || !description.loadFromXml(*xml))
            continue;
        const auto id = static_cast<PartId>(part);
        if (!load(id, description))
            continue;
        juce::MemoryBlock state;
        if (state.fromBase64Encoding(slot.getProperty(kStateProperty).toString()) && state.getSize() > 0)
            instance(id)->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        setBypassed(id, slot.getProperty(kBypassProperty, false));
    }
}

void HostedInstrumentRack::beginBlock() noexcept
{
    epoch.fetch_add(1);
    for (auto& slot : active)
        if (auto* hosted = slot.load())
            hosted->midi.clear();
}

void HostedInstrumentRack::endBlock() noexcept
{
    epoch.fetch_add(1);
}

bool HostedInstrumentRack::replacesInternal(PartId part) const noexcept
{
    const auto* hosted = active[indexOf(part)].load();
    return hosted != nullptr && !hosted->bypassed.load(std::memory_order_relaxed);
}

void HostedInstrumentRack::addMessage(PartId part, const std::uint8_t* bytes, int size, int sampleOffset) noexcept
{
    if (auto* hosted = active[indexOf(part)].load())
        hosted->midi.addEvent(bytes, size, sampleOffset);
}

void HostedInstrumentRack::silence(Hosted& hosted) noexcept
{
    for (int channel = 1; channel <= kMidiChannels; ++channel)
        hosted.midi.addEvent(juce::MidiMessage::controllerEvent(channel, kAllNotesOff, 0), 0);
}

void HostedInstrumentRack::render(float* const* main, int mainChannels, int numSamples, const PartSettingsSet& parts,
                                  float masterGain) noexcept
{
    for (std::size_t index = 0; index < active.size(); ++index)
    {
        Hosted* hosted = active[index].load();
        if (hosted == nullptr)
            continue;
        const bool bypassed = hosted->bypassed.load(std::memory_order_relaxed);
        if (bypassed)
        {
            hosted->wasBypassed = true;
            continue;
        }
        if (hosted->wasBypassed)
        {
            silence(*hosted);
            hosted->wasBypassed = false;
        }
        if (numSamples > hosted->audio.getNumSamples())
            continue;

        juce::AudioBuffer<float> block(hosted->audio.getArrayOfWritePointers(), hosted->audio.getNumChannels(),
                                       numSamples);
        block.clear();
        hosted->plugin->processBlock(block, hosted->midi);
        hosted->midi.clear();

        const PartSettings& part = parts[index];
        const float level = std::pow(kDecade, part.levelDb / kDecibelsPerDecade) * masterGain;
        const float pan = std::clamp(part.panInternal, -1.0f, 1.0f);
        const float leftGain = level * std::min(1.0f, 1.0f - pan);
        const float rightGain = level * std::min(1.0f, 1.0f + pan);
        const int sourceChannels = std::min(hosted->plugin->getTotalNumOutputChannels(), block.getNumChannels());
        if (sourceChannels <= 0 || mainChannels <= 0)
            continue;
        const float* left = block.getReadPointer(0);
        const float* right = block.getReadPointer(sourceChannels >= kStereoChannels ? 1 : 0);
        for (int sample = 0; sample < numSamples; ++sample)
        {
            if (mainChannels >= kStereoChannels)
            {
                main[0][sample] += left[sample] * leftGain;
                main[1][sample] += right[sample] * rightGain;
            }
            else
            {
                main[0][sample] += kMonoMix * (left[sample] * leftGain + right[sample] * rightGain);
            }
        }
    }
}
}
