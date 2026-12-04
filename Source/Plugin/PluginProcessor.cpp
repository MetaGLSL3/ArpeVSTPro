#include "Plugin/PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Core/Improv/InteractionListener.h"
#include "Core/Theory/ChordDetector.h"
#include "Core/Theory/ChordParser.h"
#include "Core/Theory/Note.h"
#include "Plugin/Parameters.h"
#include "Plugin/StandaloneMidiOutput.h"
#include "Ui/PluginEditor.h"

namespace arpe
{
namespace
{
constexpr int kSingleProgram = 1;
constexpr int kOnlyProgramIndex = 0;
constexpr double kNoTailSeconds = 0.0;
constexpr double kSecondsPerMinute = 60.0;

constexpr std::uint8_t kStatusMask = 0xF0;
constexpr std::uint8_t kChannelMask = 0x0F;
constexpr std::uint8_t kNoteOffStatus = 0x80;
constexpr std::uint8_t kNoteOnStatus = 0x90;
constexpr std::uint8_t kControllerStatus = 0xB0;
constexpr std::uint8_t kPitchBendStatus = 0xE0;
constexpr std::uint8_t kProgramChangeStatus = 0xC0;
constexpr int kProgramMessageBytes = 2;
constexpr int kDataMask = 0x7F;
constexpr int kDataBits = 7;
constexpr int kNoteMessageBytes = 3;
constexpr int kStatusByte = 0;
constexpr int kNoteByte = 1;
constexpr int kVelocityByte = 2;
constexpr int kFirstChannel = 1;
constexpr std::uint8_t kMaximumHeldCount = 255;
constexpr int kNoHeldNote = -1;

const juce::Identifier kParameterStateType{"Parameters"};
const juce::String kPresetChooserPattern{"*.arpepreset"};
const juce::String kDefaultProgramName{"Default"};
const juce::String kMainBusName{"Main"};
const std::array<juce::String, kPartCount> kPartBusNames{"Voices", "Arp", "Improv", "Bass", "Comp", "Drums"};
constexpr int kMainBus = 0;
constexpr int kFirstPartBus = 1;
constexpr int kStereoChannelCount = 2;
}

PluginProcessor::BusesProperties PluginProcessor::makeBusesProperties()
{
    auto properties = BusesProperties().withOutput(kMainBusName, juce::AudioChannelSet::stereo(), true);
    if (juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone)
        return properties;
    for (const auto& name : kPartBusNames)
        properties = properties.withOutput(name, juce::AudioChannelSet::stereo(), false);
    return properties;
}

PluginProcessor::PluginProcessor()
    : juce::AudioProcessor(makeBusesProperties()),
      state(*this, nullptr, kParameterStateType, createParameterLayout(wrapperType != wrapperType_VST3,
                                                                          wrapperType != wrapperType_Standalone)),
      cache(state)
{
    setProgressionText(kFactoryProgressions[0]);
    if (wrapperType == wrapperType_Standalone)
        releaseSink = sendToStandaloneMidiOutput;
}

void PluginProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : currentSampleRate;
    preparedBlockSize = std::max(1, maximumExpectedSamplesPerBlock);
    engine.prepare(currentSampleRate);
    synth.prepare(currentSampleRate);
    outputMidi.ensureSize(kMidiReservationBytes);
    heldInputNotes.fill(0);
    lastDetectedMask = 0;
}

void PluginProcessor::releaseResources()
{
    releaseRequested.store(true);
    releaseThroughSink();
    synth.reset();
}

void PluginProcessor::releaseThroughSink()
{
    if (!releaseSink)
        return;

    messages.clear();
    engine.releaseAll(0, messages);
    outputMidi.clear();
    outputEventCount = 0;
    appendMessages(messages, 0);
    if (!outputMidi.isEmpty())
        releaseSink(outputMidi);
    outputMidi.clear();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    const bool outputIsMonoOrStereo =
        output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
    if (!outputIsMonoOrStereo || !layouts.getMainInputChannelSet().isDisabled())
        return false;
    for (int bus = kFirstPartBus; bus < layouts.outputBuses.size(); ++bus)
    {
        const auto set = layouts.getChannelSet(false, bus);
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

OutputLayout PluginProcessor::outputLayout() const noexcept
{
    const auto* main = getBus(false, kMainBus);
    OutputLayout layout = OutputLayout::mainOnly(main != nullptr ? main->getNumberOfChannels() : 0);
    for (int part = 0; part < kPartCount; ++part)
    {
        const int busIndex = kFirstPartBus + part;
        const auto* bus = getBus(false, busIndex);
        if (bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == kStereoChannelCount)
            layout.partChannels[static_cast<std::size_t>(part)] =
                getChannelIndexInProcessBlockBuffer(false, busIndex, 0);
    }
    return layout;
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    const juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    pullProgression();
    if (releaseRequested.exchange(false))
        engine.requestRelease();
    if (programResendRequested.exchange(false))
        engine.requestProgramResend();

    const EngineSettings settings = cache.build();
    outputMidi.clear();
    outputEventCount = 0;
    readMidiInput(midiMessages, settings);

    const HostTransport host = TransportClock::readHost(getPlayHead());

    engine.beginBlock();
    const OutputLayout outputs = outputLayout();
    const int totalSamples = buffer.getNumSamples();
    int position = 0;
    double blockPpq = 0.0;
    do
    {
        const int chunk = std::min(preparedBlockSize, totalSamples - position);
        renderChunk(buffer, settings, hostForChunk(host, position), outputs, position, chunk);
        if (position == 0)
            blockPpq = engine.lastBlock().ppqStart;
        position += chunk;
    } while (position < totalSamples);

    midiMessages.swapWith(outputMidi);
    publishSnapshots(blockPpq);
}

void PluginProcessor::publishSnapshots(double blockPpq) noexcept
{
    engine.fillSnapshot(snapshot, blockPpq, activeRevision);
    publisher.publish(snapshot);
    for (const auto& event : engine.visualEvents())
        publisher.pushNote(event);
}

void PluginProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    buffer.clear();
    outputMidi.clear();
    outputEventCount = 0;
    messages.clear();
    engine.releaseAll(0, messages);
    appendMessages(messages, 0);
    synth.reset();
    midiMessages.swapWith(outputMidi);
}

void PluginProcessor::renderChunk(juce::AudioBuffer<float>& buffer, const EngineSettings& settings,
                                  const HostTransport& host, const OutputLayout& outputs, int position,
                                  int numSamples) noexcept
{
    messages.clear();
    chunkLeads.clear();
    for (const LeadEvent& lead : blockLeads)
        if (lead.sample >= position && lead.sample < position + numSamples)
            chunkLeads.push_back({lead.sample - position, lead.note, lead.velocity, lead.on});
    engine.setLeadInput(chunkLeads.begin(), static_cast<int>(chunkLeads.size()));
    const auto budget = static_cast<std::size_t>(std::max(0, kMaxOutputEvents - outputEventCount));
    engine.process(settings, host, numSamples, budget, messages);
    appendControls(engine.programMessages(), position);
    appendMessages(messages, position);
    appendControls(engine.controlMessages(), position);

    synth.configure(settings.sound, settings.parts, engine.lastBlock().samplesPerQuarter);
    juce::AudioBuffer<float> chunk(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), position, numSamples);
    synth.render(chunk, messages, outputs);
}

void PluginProcessor::appendMessages(const MidiNoteMessages& notes, int position) noexcept
{
    for (const auto& note : notes)
    {
        if (note.isNoteOn && outputEventCount >= kMaxOutputEvents)
            continue;

        const auto status = static_cast<std::uint8_t>((note.isNoteOn ? kNoteOnStatus : kNoteOffStatus) |
                                                      ((note.channel - kFirstChannel) & kChannelMask));
        const std::uint8_t bytes[kNoteMessageBytes]{status, note.note, note.velocity};
        outputMidi.addEvent(bytes, kNoteMessageBytes, position + note.sampleOffset);
        ++outputEventCount;
    }
}

void PluginProcessor::appendControls(const MidiControlMessages& controls, int position) noexcept
{
    for (const auto& control : controls)
    {
        if (outputEventCount >= kMaxOutputEvents)
            return;
        const auto channelBits = static_cast<std::uint8_t>((control.channel - kFirstChannel) & kChannelMask);
        std::uint8_t bytes[kNoteMessageBytes]{};
        if (control.kind == ControlKind::ProgramChange)
        {
            const std::uint8_t program[kProgramMessageBytes]{
                static_cast<std::uint8_t>(kProgramChangeStatus | channelBits),
                static_cast<std::uint8_t>(control.number & kDataMask)};
            outputMidi.addEvent(program, kProgramMessageBytes, position + control.sampleOffset);
            ++outputEventCount;
            continue;
        }
        if (control.kind == ControlKind::PitchBend)
        {
            bytes[kStatusByte] = static_cast<std::uint8_t>(kPitchBendStatus | channelBits);
            bytes[kNoteByte] = static_cast<std::uint8_t>(control.value & kDataMask);
            bytes[kVelocityByte] = static_cast<std::uint8_t>((control.value >> kDataBits) & kDataMask);
        }
        else
        {
            bytes[kStatusByte] = static_cast<std::uint8_t>(kControllerStatus | channelBits);
            bytes[kNoteByte] = static_cast<std::uint8_t>(control.number & kDataMask);
            bytes[kVelocityByte] = static_cast<std::uint8_t>(control.value & kDataMask);
        }
        outputMidi.addEvent(bytes, kNoteMessageBytes, position + control.sampleOffset);
        ++outputEventCount;
    }
}

HostTransport PluginProcessor::hostForChunk(const HostTransport& host, int position) const noexcept
{
    if (position == 0 || !host.hasPosition || !host.playing || host.bpm <= 0.0)
        return host;

    HostTransport chunk = host;
    chunk.ppq += static_cast<double>(position) * host.bpm / (kSecondsPerMinute * currentSampleRate);

    const double loopLength = host.loopEnd - host.loopStart;
    if (host.looping && loopLength > 0.0 && chunk.ppq >= host.loopEnd)
        chunk.ppq = host.loopStart + std::fmod(chunk.ppq - host.loopStart, loopLength);
    return chunk;
}

void PluginProcessor::readMidiInput(const juce::MidiBuffer& input, const EngineSettings& settings) noexcept
{
    const ChordSource source = settings.chordSource;
    const bool liveChords = source == ChordSource::LiveMidi;
    blockLeads.clear();
    for (const auto metadata : input)
    {
        const bool isNote = metadata.numBytes >= kNoteMessageBytes &&
                            ((metadata.data[kStatusByte] & kStatusMask) == kNoteOnStatus ||
                             (metadata.data[kStatusByte] & kStatusMask) == kNoteOffStatus);
        if (!isNote)
        {
            if (outputEventCount < kMaxOutputEvents)
            {
                outputMidi.addEvent(metadata.data, metadata.numBytes, metadata.samplePosition);
                ++outputEventCount;
            }
            continue;
        }

        const int channel = (metadata.data[kStatusByte] & kChannelMask) + kFirstChannel;
        if (InteractionListener::isLeadNote(channel, metadata.data[kNoteByte], settings.improv, liveChords))
        {
            const bool leadOn = (metadata.data[kStatusByte] & kStatusMask) == kNoteOnStatus &&
                                metadata.data[kVelocityByte] > 0;
            blockLeads.push_back({metadata.samplePosition, metadata.data[kNoteByte], metadata.data[kVelocityByte], leadOn});
            continue;
        }

        const auto note = static_cast<std::size_t>(metadata.data[kNoteByte] % NoteTracker::kNotes);
        const bool isNoteOn = (metadata.data[kStatusByte] & kStatusMask) == kNoteOnStatus &&
                              metadata.data[kVelocityByte] > 0;
        auto& count = heldInputNotes[note];
        if (isNoteOn)
            count = count < kMaximumHeldCount ? static_cast<std::uint8_t>(count + 1) : count;
        else if (count > 0)
            count = static_cast<std::uint8_t>(count - 1);
    }

    if (source != lastChordSource)
    {
        lastChordSource = source;
        lastDetectedMask = 0;
    }

    if (source == ChordSource::LiveMidi)
        detectLiveChord();
}

void PluginProcessor::detectLiveChord() noexcept
{
    std::uint16_t mask = 0;
    int lowest = kNoHeldNote;
    for (int note = 0; note < NoteTracker::kNotes; ++note)
    {
        if (heldInputNotes[static_cast<std::size_t>(note)] == 0)
            continue;
        mask = static_cast<std::uint16_t>(mask | (1u << pitchClassOf(note)));
        lowest = lowest == kNoHeldNote ? note : lowest;
    }

    if (mask == lastDetectedMask)
        return;
    lastDetectedMask = mask;

    if (lowest == kNoHeldNote)
        return;
    if (const auto chord = ChordDetector::detect(mask, lowest))
        engine.setLiveChord(*chord);
}

void PluginProcessor::pullProgression() noexcept
{
    if (!progressionBuffer.pull())
        return;

    engine.setProgression(progressionBuffer.readSlot());
    activeRevision = progressionBuffer.readSlot().progression.revision;
}

void PluginProcessor::publishProgression()
{
    const auto parsed = ChordParser::parseProgression(progressionModelText.toStdString());
    AnalyzedProgression& slot = progressionBuffer.writeSlot();
    slot.progression = parsed.progression;
    slot.progression.revision = ++progressionRevision;
    slot.analysis = KeyAnalyzer::analyze(slot.progression);
    progressionBuffer.publish();
}

bool PluginProcessor::setProgressionText(const juce::String& text)
{
    if (!StateSerializer::isValidProgression(text))
        return false;

    progressionModelText = StateSerializer::canonicalProgression(text);
    publishProgression();
    return true;
}

bool PluginProcessor::loadFactoryProgression(int index)
{
    if (index < 0 || index >= static_cast<int>(kFactoryProgressions.size()))
        return false;
    return setProgressionText(kFactoryProgressions[static_cast<std::size_t>(index)]);
}

void PluginProcessor::setUiScale(float newScale) noexcept
{
    scale = std::clamp(newScale, StateSerializer::kMinimumUiScale, StateSerializer::kMaximumUiScale);
}

PluginState PluginProcessor::currentState()
{
    return {state.copyState(), progressionModelText, scale, sections};
}

void PluginProcessor::applyState(const PluginState& restored)
{
    state.replaceState(restored.parameters);
    programResendRequested.store(true);
    progressionModelText = restored.progressionText;
    sections = restored.sections;
    if (restored.uiScale.has_value())
        scale = *restored.uiScale;
    publishProgression();
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    StateSerializer::writeBinary(currentState(), destination);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (const auto restored = StateSerializer::readBinary(data, sizeInBytes, state.state.getType()))
        applyState(*restored);
}

bool PluginProcessor::savePreset(const juce::File& file)
{
    return StateSerializer::writePreset(currentState(), file);
}

bool PluginProcessor::loadPreset(const juce::File& file)
{
    const auto restored = StateSerializer::readPreset(file, state.state.getType());
    if (!restored.has_value())
        return false;

    applyState(*restored);
    return true;
}

void PluginProcessor::savePresetAsync()
{
    StateSerializer::presetFolder().createDirectory();
    presetChooser = std::make_unique<juce::FileChooser>("Save Preset", StateSerializer::presetFolder(),
                                                        kPresetChooserPattern);
    const int flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                      juce::FileBrowserComponent::warnAboutOverwriting;
    presetChooser->launchAsync(flags, [this](const juce::FileChooser& chooser) {
        const auto file = chooser.getResult();
        if (file != juce::File())
            savePreset(file.withFileExtension(StateSerializer::presetExtension));
    });
}

void PluginProcessor::loadPresetAsync()
{
    presetChooser = std::make_unique<juce::FileChooser>("Load Preset", StateSerializer::presetFolder(),
                                                        kPresetChooserPattern);
    const int flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    presetChooser->launchAsync(flags, [this](const juce::FileChooser& chooser) {
        const auto file = chooser.getResult();
        if (file.existsAsFile())
            loadPreset(file);
    });
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor(*this);
}

bool PluginProcessor::hasEditor() const
{
    return true;
}

const juce::String PluginProcessor::getName() const
{
    return JucePlugin_Name;
}

bool PluginProcessor::acceptsMidi() const
{
    return true;
}

bool PluginProcessor::producesMidi() const
{
    return true;
}

bool PluginProcessor::isMidiEffect() const
{
    return false;
}

double PluginProcessor::getTailLengthSeconds() const
{
    return kNoTailSeconds;
}

int PluginProcessor::getNumPrograms()
{
    return kSingleProgram;
}

int PluginProcessor::getCurrentProgram()
{
    return kOnlyProgramIndex;
}

void PluginProcessor::setCurrentProgram(int)
{
}

const juce::String PluginProcessor::getProgramName(int)
{
    return kDefaultProgramName;
}

void PluginProcessor::changeProgramName(int, const juce::String&)
{
}

int PluginProcessor::currentSeed() const
{
    const auto* parameter = state.getParameter(ParameterIds::seed);
    return juce::roundToInt(parameter->convertFrom0to1(parameter->getValue()));
}

void PluginProcessor::setSeed(int seed)
{
    auto* parameter = state.getParameter(ParameterIds::seed);
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1(static_cast<float>(seed)));
    parameter->endChangeGesture();
}

void PluginProcessor::newIdea()
{
    const int current = currentSeed();
    const auto range = state.getParameter(ParameterIds::seed)->getNormalisableRange();
    const int lowest = juce::roundToInt(range.start);
    const int span = juce::roundToInt(range.end) - lowest + 1;
    int next = current;
    auto& random = juce::Random::getSystemRandom();
    while (next == current)
        next = lowest + random.nextInt(span);
    seeds.push(current);
    setSeed(next);
}

bool PluginProcessor::recallSeed(int index)
{
    if (index < 0 || index >= seeds.size())
        return false;
    const int recalled = seeds.at(index);
    const int current = currentSeed();
    if (recalled == current)
        return true;
    seeds.push(current);
    setSeed(recalled);
    return true;
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new arpe::PluginProcessor();
}
