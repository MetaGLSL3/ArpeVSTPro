#include "Plugin/PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Core/Improv/InteractionListener.h"
#include "Core/Song/SectionProfile.h"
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
constexpr int kControllerMessageBytes = 3;
constexpr int kControllerByte = 1;
constexpr int kControllerValueByte = 2;
const juce::Identifier kFavouritePresetType{"Preset"};
const juce::Identifier kFavouriteNameProperty{"name"};

class ProgressionChange final : public juce::UndoableAction
{
public:
    ProgressionChange(PluginProcessor& owner, juce::String before, juce::String after)
        : processor(owner), previous(std::move(before)), next(std::move(after))
    {
    }

    bool perform() override
    {
        processor.replaceProgressionText(next);
        return true;
    }

    bool undo() override
    {
        processor.replaceProgressionText(previous);
        return true;
    }

private:
    PluginProcessor& processor;
    juce::String previous;
    juce::String next;
};

std::size_t indexOf(PluginProcessor::CompareSlot slot)
{
    return slot == PluginProcessor::CompareSlot::A ? 0u : 1u;
}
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
      state(*this, &history, kParameterStateType, createParameterLayout(wrapperType != wrapperType_VST3,
                                                                          wrapperType != wrapperType_Standalone)),
      cache(state), factoryPresets(StateSerializer::factoryPresetFolder()), userPresets(StateSerializer::presetFolder())
{
    songPlanBuffer = std::make_unique<TripleBuffer<SongPlan>>();
    replaceProgressionText(StateSerializer::canonicalProgression(kFactoryProgressions[0].text));
    const juce::StringArray songIds{
        ParameterIds::songOn,       ParameterIds::songSource,  ParameterIds::songStyle,
        ParameterIds::songRoot,     ParameterIds::songMode,    ParameterIds::songForm,
        ParameterIds::songLengthUnit, ParameterIds::songSeconds, ParameterIds::songBarsTarget,
        ParameterIds::songFit,      ParameterIds::songIntroBars, ParameterIds::songVerses,
        ParameterIds::songVerseBars, ParameterIds::songPreChorus, ParameterIds::songPreChorusBars,
        ParameterIds::songChoruses, ParameterIds::songChorusBars, ParameterIds::songBridges,
        ParameterIds::songBridgeBars, ParameterIds::songSolos, ParameterIds::songSoloBars,
        ParameterIds::songBreakdown, ParameterIds::songBreakdownBars, ParameterIds::songOutroBars,
        ParameterIds::songEnd, ParameterIds::songSeed, ParameterIds::songSeedLock};
    for (const auto& id : songIds)
        state.addParameterListener(id, this);
    rebuildSongPlan();
    startTimerHz(1);
    if (wrapperType == wrapperType_Standalone)
    {
        releaseSink = sendToStandaloneMidiOutput;
        createStandaloneServices();
    }
}

void PluginProcessor::createStandaloneServices()
{
    midiRouter = std::make_unique<PartMidiRouter>();
    rack = std::make_unique<HostedInstrumentRack>();
    auto* settings = standaloneSettings();
    scanner = std::make_unique<PluginScanner>(rack->formats(), settings);
    if (settings != nullptr)
        midiRouter->loadFrom(*settings);
}

void PluginProcessor::setPartMidiDevice(PartId part, const juce::String& identifier)
{
    if (midiRouter == nullptr)
        return;
    midiRouter->setDevice(part, identifier);
    if (auto* settings = standaloneSettings())
        midiRouter->saveTo(*settings);
}

void PluginProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : currentSampleRate;
    preparedBlockSize = std::max(1, maximumExpectedSamplesPerBlock);
    engine.prepare(currentSampleRate);
    synth.prepare(currentSampleRate);
    if (rack != nullptr)
        rack->prepare(currentSampleRate, preparedBlockSize);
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
    publishSongPlan(settings);
    outputMidi.clear();
    outputEventCount = 0;
    if (rack != nullptr)
        rack->beginBlock();
    if (midiRouter != nullptr)
        midiRouter->applyChanges([this](PartId part, const PartMidiRouter::HeldNotes& held) {
            releaseOnGlobal(part, held);
        });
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

    if (settings.song.on && settings.song.end == SongEnd::Stop && engine.songModeActive())
    {
        const SongPlan& plan = engine.currentSongPlan();
        const double endPpq = plan.meter.barStart(plan.totalBars);
        if (engine.lastBlock().ppqEnd >= endPpq)
        {
            if (auto* play = state.getParameter(ParameterIds::play))
                play->setValueNotifyingHost(0.0f);
        }
    }

    if (rack != nullptr)
        rack->endBlock();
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
    captureNotes();

    synth.configure(settings.sound, settings.parts, engine.lastBlock().samplesPerQuarter);
    juce::AudioBuffer<float> chunk(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), position, numSamples);
    if (rack == nullptr)
    {
        synth.render(chunk, messages, outputs);
        return;
    }
    filterInternal();
    synth.render(chunk, internalMessages, outputs);
    feedHosted(numSamples);
    rack->render(chunk.getArrayOfWritePointers(), std::min(outputs.mainChannels, chunk.getNumChannels()), numSamples,
                 settings.parts, settings.sound.masterGain);
}

int PluginProcessor::encode(const MidiNoteMessage& note, std::uint8_t* bytes) noexcept
{
    bytes[kStatusByte] = static_cast<std::uint8_t>((note.isNoteOn ? kNoteOnStatus : kNoteOffStatus) |
                                                   ((note.channel - kFirstChannel) & kChannelMask));
    bytes[kNoteByte] = note.note;
    bytes[kVelocityByte] = note.velocity;
    return kNoteMessageBytes;
}

int PluginProcessor::encode(const MidiControlMessage& control, std::uint8_t* bytes) noexcept
{
    const auto channelBits = static_cast<std::uint8_t>((control.channel - kFirstChannel) & kChannelMask);
    if (control.kind == ControlKind::ProgramChange)
    {
        bytes[kStatusByte] = static_cast<std::uint8_t>(kProgramChangeStatus | channelBits);
        bytes[kNoteByte] = static_cast<std::uint8_t>(control.number & kDataMask);
        return kProgramMessageBytes;
    }
    if (control.kind == ControlKind::PitchBend)
    {
        bytes[kStatusByte] = static_cast<std::uint8_t>(kPitchBendStatus | channelBits);
        bytes[kNoteByte] = static_cast<std::uint8_t>(control.value & kDataMask);
        bytes[kVelocityByte] = static_cast<std::uint8_t>((control.value >> kDataBits) & kDataMask);
        return kNoteMessageBytes;
    }
    bytes[kStatusByte] = static_cast<std::uint8_t>(kControllerStatus | channelBits);
    bytes[kNoteByte] = static_cast<std::uint8_t>(control.number & kDataMask);
    bytes[kVelocityByte] = static_cast<std::uint8_t>(control.value & kDataMask);
    return kNoteMessageBytes;
}

void PluginProcessor::addMidi(PartId part, const std::uint8_t* bytes, int size, int sampleOffset) noexcept
{
    if (midiRouter != nullptr && midiRouter->route(part, bytes, size))
        return;
    outputMidi.addEvent(bytes, size, sampleOffset);
}

void PluginProcessor::appendMessages(const MidiNoteMessages& notes, int position) noexcept
{
    for (const auto& note : notes)
    {
        if (note.isNoteOn && outputEventCount >= kMaxOutputEvents)
            continue;
        std::uint8_t bytes[kNoteMessageBytes]{};
        const int size = encode(note, bytes);
        addMidi(note.source, bytes, size, position + note.sampleOffset);
        ++outputEventCount;
    }
}

void PluginProcessor::appendControls(const MidiControlMessages& controls, int position) noexcept
{
    for (const auto& control : controls)
    {
        if (outputEventCount >= kMaxOutputEvents)
            return;
        std::uint8_t bytes[kNoteMessageBytes]{};
        const int size = encode(control, bytes);
        addMidi(control.part, bytes, size, position + control.sampleOffset);
        ++outputEventCount;
    }
}

void PluginProcessor::releaseOnGlobal(PartId, const PartMidiRouter::HeldNotes& held) noexcept
{
    for (int channel = 0; channel < PartMidiRouter::kChannels; ++channel)
        for (int note = 0; note < PartMidiRouter::kNotes; ++note)
            if (held.test(static_cast<std::size_t>(channel * PartMidiRouter::kNotes + note)))
            {
                const std::uint8_t bytes[kNoteMessageBytes]{static_cast<std::uint8_t>(kNoteOffStatus | channel),
                                                            static_cast<std::uint8_t>(note), 0};
                outputMidi.addEvent(bytes, kNoteMessageBytes, 0);
            }
}

void PluginProcessor::captureNotes() noexcept
{
    const ClockBlock& clock = engine.lastBlock();
    if (clock.samplesPerQuarter <= 0.0)
        return;
    for (const auto& note : messages)
        capture.push({clock.ppqStart + static_cast<double>(note.sampleOffset) / clock.samplesPerQuarter,
                      static_cast<std::uint8_t>(note.source), note.channel, note.note, note.velocity,
                      note.isNoteOn && note.velocity > 0});
}

void PluginProcessor::drainCapture()
{
    recorder.drain(capture, cache.build().meter.beatsPerBar());
    ChordVoiceSnapshot captureSnapshot;
    engine.fillSnapshot(captureSnapshot, engine.lastBlock().ppqStart, activeRevision);
    if (captureSnapshot.songBars > 0 && captureSnapshot.sectionIndex != capturedSection)
    {
        capturedSection = captureSnapshot.sectionIndex;
        const juce::String name =
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::Intro) ? "Intro" :
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::Verse) ? "Verse" :
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::PreChorus) ? "Pre-Chorus" :
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::Chorus) ? "Chorus" :
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::Bridge) ? "Bridge" :
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::Solo) ? "Solo" :
            captureSnapshot.sectionType == static_cast<std::uint8_t>(SectionType::Breakdown) ? "Breakdown" : "Outro";
        const double beatsPerBar = captureSnapshot.beatsPerBar;
        const double ppq = captureSnapshot.songBar * beatsPerBar;
        recorder.addMarker(ppq, name);
    }
}

void PluginProcessor::filterInternal() noexcept
{
    internalMessages.clear();
    for (std::size_t part = 0; part < hostedParts.size(); ++part)
    {
        const bool hosted = rack->replacesInternal(static_cast<PartId>(part));
        if (hosted && !hostedParts[part])
            synth.releasePart(static_cast<PartId>(part));
        hostedParts[part] = hosted;
    }
    for (const auto& message : messages)
        if (!hostedParts[indexOf(message.source)])
            internalMessages.push_back(message);
}

void PluginProcessor::feedHosted(int numSamples) noexcept
{
    std::uint8_t bytes[kNoteMessageBytes]{};
    for (const auto* controls : {&engine.programMessages(), &engine.controlMessages()})
        for (const auto& control : *controls)
            rack->addMessage(control.part, bytes, encode(control, bytes), std::clamp(control.sampleOffset, 0, numSamples - 1));
    for (const auto& note : messages)
        rack->addMessage(note.source, bytes, encode(note, bytes), std::clamp(note.sampleOffset, 0, numSamples - 1));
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
            if (metadata.numBytes >= kControllerMessageBytes &&
                (metadata.data[kStatusByte] & kStatusMask) == kControllerStatus)
                learn.push((metadata.data[kStatusByte] & kChannelMask) + kFirstChannel, metadata.data[kControllerByte],
                           metadata.data[kControllerValueByte]);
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
            if (outputEventCount < kMaxOutputEvents)
            {
                outputMidi.addEvent(metadata.data, metadata.numBytes, metadata.samplePosition);
                ++outputEventCount;
            }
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

    const auto canonical = StateSerializer::canonicalProgression(text);
    if (canonical == progressionModelText)
        return true;
    beginEdit();
    history.perform(new ProgressionChange(*this, progressionModelText, canonical));
    beginEdit();
    return true;
}

void PluginProcessor::replaceProgressionText(const juce::String& text)
{
    progressionModelText = text;
    publishProgression();
}

void PluginProcessor::beginEdit()
{
    state.copyState();
    history.beginNewTransaction();
}

bool PluginProcessor::undo()
{
    beginEdit();
    return history.undo();
}

bool PluginProcessor::redo()
{
    beginEdit();
    return history.redo();
}

void PluginProcessor::switchCompare()
{
    getStateInformation(compareStates[indexOf(activeSlot)]);
    activeSlot = activeSlot == CompareSlot::A ? CompareSlot::B : CompareSlot::A;
    const auto& target = compareStates[indexOf(activeSlot)];
    if (target.getSize() > 0)
        setStateInformation(target.getData(), static_cast<int>(target.getSize()));
}

void PluginProcessor::copyAToB()
{
    if (activeSlot == CompareSlot::A)
    {
        getStateInformation(compareStates[indexOf(CompareSlot::B)]);
        return;
    }
    const auto& source = compareStates[indexOf(CompareSlot::A)];
    compareStates[indexOf(CompareSlot::B)] = source;
    if (source.getSize() > 0)
        setStateInformation(source.getData(), static_cast<int>(source.getSize()));
}

juce::StringArray PluginProcessor::favouritePresets() const
{
    juce::StringArray names;
    for (const auto& child : sections.favorites)
        if (child.hasType(kFavouritePresetType))
            names.addIfNotAlreadyThere(child.getProperty(kFavouriteNameProperty).toString());
    return names;
}

void PluginProcessor::setFavourite(const juce::String& presetName, bool favourite)
{
    if (!sections.favorites.isValid())
        sections.favorites = juce::ValueTree{"Favorites"};
    for (int index = sections.favorites.getNumChildren(); --index >= 0;)
        if (sections.favorites.getChild(index).getProperty(kFavouriteNameProperty).toString() == presetName)
            sections.favorites.removeChild(index, nullptr);
    if (!favourite)
        return;
    juce::ValueTree child{kFavouritePresetType};
    child.setProperty(kFavouriteNameProperty, presetName, nullptr);
    sections.favorites.appendChild(child, nullptr);
}

void PluginProcessor::setPresetFolders(const juce::File& factory, const juce::File& user)
{
    factoryPresets = factory;
    userPresets = user;
}

PresetLibrary PluginProcessor::presetLibrary() const
{
    PresetLibrary library{factoryPresets, userPresets};
    library.scan();
    return library;
}

bool PluginProcessor::loadNeighbourPreset(int step)
{
    const auto next = presetLibrary().neighbour(presetFile, step);
    return next.has_value() && loadPreset(next->file);
}

void PluginProcessor::setInspireLock(InspireSection section, bool locked)
{
    locks[static_cast<std::size_t>(section)] = locked;
}

void PluginProcessor::inspire(std::uint32_t seed)
{
    beginEdit();
    Inspire::apply(state, locks, seed);
    beginEdit();
}

bool PluginProcessor::loadFactoryProgression(int index)
{
    if (index < 0 || index >= static_cast<int>(kFactoryProgressions.size()))
        return false;
    return setProgressionText(kFactoryProgressions[static_cast<std::size_t>(index)].text);
}

void PluginProcessor::setUiScale(float newScale) noexcept
{
    scale = std::clamp(newScale, StateSerializer::kMinimumUiScale, StateSerializer::kMaximumUiScale);
}

PluginState PluginProcessor::currentState()
{
    if (rack != nullptr)
        sections.hostedInstruments = rack->save();
    sections.midiLearn = learn.save();
    return {state.copyState(), progressionModelText, scale, sections, loadedMetadata};
}

void PluginProcessor::applyState(const PluginState& restored)
{
    state.replaceState(restored.parameters);
    programResendRequested.store(true);
    progressionModelText = restored.progressionText;
    sections = restored.sections;
    loadedMetadata = restored.metadata;
    learn.restore(sections.midiLearn);
    if (rack != nullptr)
        rack->restore(sections.hostedInstruments);
    if (restored.uiScale.has_value())
        scale = *restored.uiScale;
    publishProgression();
    rebuildSongPlan();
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
    auto preset = currentState();
    preset.sections.favorites = {};
    preset.sections.midiLearn = {};
    return StateSerializer::writePreset(preset, file);
}

bool PluginProcessor::loadPreset(const juce::File& file)
{
    auto restored = StateSerializer::readPreset(file, state.state.getType());
    if (!restored.has_value())
        return false;

    restored->sections.favorites = sections.favorites;
    restored->sections.midiLearn = learn.save();
    applyState(*restored);
    presetFile = file;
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

void PluginProcessor::parameterChanged(const juce::String& parameterId, float)
{
    if (parameterId.startsWith("song"))
        songRebuildPending = true;
}

void PluginProcessor::timerCallback()
{
    if (!songRebuildPending)
        return;
    songRebuildPending = false;
    const EngineSettings settings = cache.build();
    if (settings.song.on)
        rebuildSongPlan();
}

void PluginProcessor::rebuildSongPlan() noexcept
{
    const EngineSettings settings = cache.build();
    SongInputs inputs;
    inputs.settings = settings.song;
    inputs.bpm = settings.bpm;
    inputs.meter = settings.meter;
    inputs.progression = progressionModelText.toStdString();
    SongPlan& plan = songPlanBuffer->writeSlot();
    plan = SongPlan{};
    SongBuilder::build(inputs, plan);
    songPlanBuffer->publish();
}

void PluginProcessor::publishSongPlan(const EngineSettings& settings) noexcept
{
    if (!settings.song.on)
    {
        if (engine.songModeActive())
            engine.clearSongPlan();
        return;
    }
    if (!songPlanBuffer->pull())
        return;
    SongRenderSettings render;
    render.voicing = settings.voicing;
    render.arp = settings.arp;
    render.bass = settings.bass;
    render.comp = settings.comp;
    render.drums = settings.drums;
    render.improv = settings.improv;
    render.humanize = settings.improv.humanize;
    render.seed = settings.song.seed;
    engine.setSongPlan(&songPlanBuffer->readSlot(), render);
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

void PluginProcessor::newSong()
{
    auto* parameter = state.getParameter(ParameterIds::songSeed);
    const int current = juce::roundToInt(parameter->convertFrom0to1(parameter->getValue()));
    juce::Random random;
    int next = current;
    const int span = static_cast<int>(SongSettings::kMaximumSeed);
    while (next == current)
        next = random.nextInt(span);
    seeds.push(current);
    setSeed(next);
}

void PluginProcessor::newChords()
{
    auto* parameter = state.getParameter(ParameterIds::songSeed);
    const int current = juce::roundToInt(parameter->convertFrom0to1(parameter->getValue()));
    const int next = current + 1 > static_cast<int>(SongSettings::kMaximumSeed) ? 1 : current + 1;
    setSeed(next);
}

void PluginProcessor::newGroove()
{
    auto* parameter = state.getParameter(ParameterIds::songSeed);
    const int current = juce::roundToInt(parameter->convertFrom0to1(parameter->getValue()));
    const int next = current + 97 > static_cast<int>(SongSettings::kMaximumSeed) ? 97 : current + 97;
    setSeed(next);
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

juce::String PluginProcessor::songMatrix() const
{
    const_cast<PluginProcessor*>(this)->sections.song = sections.song.isValid()
                                                        ? sections.song
                                                        : juce::ValueTree{"Song"};
    return sections.song.getProperty(StateSerializer::songMatrixProperty).toString();
}

void PluginProcessor::setSongMatrix(const juce::String& text)
{
    if (!sections.song.isValid())
        sections.song = juce::ValueTree{"Song"};
    sections.song.setProperty(StateSerializer::songMatrixProperty, text, nullptr);
    songRebuildPending = true;
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new arpe::PluginProcessor();
}
