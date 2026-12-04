#include "Plugin/Midi/MidiLearn.h"

#include <algorithm>

namespace arpe
{
namespace
{
const juce::Identifier kMappingType{"Mapping"};
const juce::Identifier kParameterProperty{"parameter"};
const juce::Identifier kChannelProperty{"channel"};
const juce::Identifier kControllerProperty{"controller"};
constexpr int kFirstChannel = 1;
constexpr int kLastChannel = 16;
constexpr int kHighestController = 127;
}

const juce::Identifier MidiLearn::sectionType{"MidiLearn"};

MidiLearn::MidiLearn(juce::AudioProcessorValueTreeState& parameterState) : state(parameterState) {}

MidiLearn::~MidiLearn()
{
    stopTimer();
}

void MidiLearn::push(int channel, int controller, int value) noexcept
{
    const auto scope = fifo.write(1);
    if (scope.blockSize1 + scope.blockSize2 == 0)
        return;
    const int index = scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2;
    events[static_cast<std::size_t>(index)] = {static_cast<std::uint8_t>(channel), static_cast<std::uint8_t>(controller),
                                               static_cast<std::uint8_t>(value)};
}

void MidiLearn::dispatchPending()
{
    const auto scope = fifo.read(fifo.getNumReady());
    for (int index = 0; index < scope.blockSize1; ++index)
        apply(events[static_cast<std::size_t>(scope.startIndex1 + index)]);
    for (int index = 0; index < scope.blockSize2; ++index)
        apply(events[static_cast<std::size_t>(scope.startIndex2 + index)]);
}

void MidiLearn::timerCallback()
{
    dispatchPending();
}

void MidiLearn::startDispatching()
{
    if (!isTimerRunning())
        startTimerHz(kDispatchHz);
}

void MidiLearn::apply(const ControllerEvent& event)
{
    if (armed.isNotEmpty())
    {
        assign(event);
        return;
    }

    for (const auto& mapping : mapped)
    {
        if (mapping.channel != event.channel || mapping.controller != event.controller)
            continue;
        auto* parameter = state.getParameter(mapping.parameterId);
        if (parameter == nullptr)
            continue;
        const float normalised = static_cast<float>(event.value) / static_cast<float>(kHighestControllerValue);
        if (parameter->getValue() == normalised)
            continue;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(normalised);
        parameter->endChangeGesture();
    }
}

void MidiLearn::assign(const ControllerEvent& event)
{
    const auto target = armed;
    armed.clear();
    mapped.erase(std::remove_if(mapped.begin(), mapped.end(),
                                [&](const MidiMapping& mapping) {
                                    return mapping.parameterId == target ||
                                           (mapping.channel == event.channel && mapping.controller == event.controller);
                                }),
                 mapped.end());
    mapped.push_back({target, event.channel, event.controller});
}

void MidiLearn::learn(const juce::String& parameterId)
{
    if (state.getParameter(parameterId) == nullptr)
        return;
    armed = parameterId;
    startDispatching();
}

void MidiLearn::cancelLearn()
{
    armed.clear();
}

void MidiLearn::forget(const juce::String& parameterId)
{
    mapped.erase(std::remove_if(mapped.begin(), mapped.end(),
                                [&](const MidiMapping& mapping) { return mapping.parameterId == parameterId; }),
                 mapped.end());
    if (armed == parameterId)
        armed.clear();
}

std::optional<MidiMapping> MidiLearn::mappingOf(const juce::String& parameterId) const
{
    for (const auto& mapping : mapped)
        if (mapping.parameterId == parameterId)
            return mapping;
    return std::nullopt;
}

juce::ValueTree MidiLearn::save() const
{
    juce::ValueTree section{sectionType};
    for (const auto& mapping : mapped)
    {
        juce::ValueTree child{kMappingType};
        child.setProperty(kParameterProperty, mapping.parameterId, nullptr);
        child.setProperty(kChannelProperty, mapping.channel, nullptr);
        child.setProperty(kControllerProperty, mapping.controller, nullptr);
        section.appendChild(child, nullptr);
    }
    return section;
}

void MidiLearn::restore(const juce::ValueTree& section)
{
    mapped.clear();
    armed.clear();
    for (const auto& child : section)
    {
        if (!child.hasType(kMappingType))
            continue;
        const MidiMapping mapping{child.getProperty(kParameterProperty).toString(),
                                  static_cast<int>(child.getProperty(kChannelProperty)),
                                  static_cast<int>(child.getProperty(kControllerProperty))};
        const bool valid = state.getParameter(mapping.parameterId) != nullptr && mapping.channel >= kFirstChannel &&
                           mapping.channel <= kLastChannel && mapping.controller >= 0 &&
                           mapping.controller <= kHighestController;
        if (valid)
            mapped.push_back(mapping);
    }
    if (!mapped.empty())
        startDispatching();
}
}
