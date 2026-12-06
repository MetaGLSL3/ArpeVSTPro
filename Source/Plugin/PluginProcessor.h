#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Core/Performance/NoteTracker.h"
#include "Core/Theory/Chord.h"
#include "Core/TripleBuffer.h"
#include "Core/Performance/CaptureFifo.h"
#include "Plugin/Midi/CaptureRecorder.h"
#include "Plugin/Midi/MidiLearn.h"
#include "Plugin/Inspire.h"
#include "Plugin/PresetLibrary.h"
#include "Plugin/ParameterCache.h"
#include "Plugin/PerformanceEngine.h"
#include "Plugin/Sound/SoundEngine.h"
#include "Plugin/Standalone/HostedInstrumentRack.h"
#include "Plugin/Standalone/PartMidiRouter.h"
#include "Plugin/Standalone/PluginScanner.h"
#include "Plugin/SeedHistory.h"
#include "Plugin/SnapshotPublisher.h"
#include "Plugin/StateSerializer.h"
#include "Core/Song/SongBuilder.h"

namespace arpe
{
class PluginProcessor final : public juce::AudioProcessor, public juce::AudioProcessorValueTreeState::Listener,
                            private juce::Timer
{
public:
    static constexpr int kMaxOutputEvents = 512;
    static constexpr std::size_t kMidiReservationBytes = 32768;

    PluginProcessor();

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destination) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& parameters() noexcept { return state; }
    void parameterChanged(const juce::String& parameterId, float newValue) override;
    bool setProgressionText(const juce::String& text);
    juce::String progressionText() const { return progressionModelText; }
    juce::String songMatrix() const;
    void setSongMatrix(const juce::String& text);
    bool loadFactoryProgression(int index);
    float uiScale() const noexcept { return scale; }
    void setUiScale(float newScale) noexcept;

    bool savePreset(const juce::File& file);
    bool loadPreset(const juce::File& file);
    void savePresetAsync();
    void loadPresetAsync();
    void requestPanic() noexcept { releaseRequested.store(true); }

    const SeedHistory& seedHistory() const noexcept { return seeds; }
    int currentSeed() const;
    void newIdea();
    void newSong();
    void newChords();
    void newGroove();
    bool recallSeed(int index);

    using ReleaseSink = std::function<void(const juce::MidiBuffer&)>;
    void setReleaseSink(ReleaseSink sink) { releaseSink = std::move(sink); }

    const PerformanceEngine& performanceEngine() const noexcept { return engine; }
    PartMidiRouter* partMidiRouter() noexcept { return midiRouter.get(); }
    EngineSettings currentSettings() const noexcept { return cache.build(); }
    CaptureFifo& captureFifo() noexcept { return capture; }
    const CaptureRecorder& captureRecorder() const noexcept { return recorder; }
    void drainCapture();
    HostedInstrumentRack* hostedInstruments() noexcept { return rack.get(); }
    PluginScanner* pluginScanner() noexcept { return scanner.get(); }
    void setPartMidiDevice(PartId part, const juce::String& identifier);
    SnapshotPublisher& snapshots() noexcept { return publisher; }
    float takePartLevel(PartId part) noexcept { return synth.takeLevel(part); }

    enum class CompareSlot
    {
        A,
        B
    };

    juce::UndoManager& undoManager() noexcept { return history; }
    void beginEdit();
    bool undo();
    bool redo();
    bool canUndo() const { return history.canUndo(); }
    bool canRedo() const { return history.canRedo(); }
    void replaceProgressionText(const juce::String& text);

    CompareSlot compareSlot() const noexcept { return activeSlot; }
    void switchCompare();
    void copyAToB();

    MidiLearn& midiLearn() noexcept { return learn; }

    juce::StringArray favouritePresets() const;
    void setFavourite(const juce::String& presetName, bool favourite);
    void setPresetFolders(const juce::File& factory, const juce::File& user);
    PresetLibrary presetLibrary() const;
    const juce::File& currentPresetFile() const noexcept { return presetFile; }
    const PresetMetadata& presetMetadata() const noexcept { return loadedMetadata; }
    bool loadNeighbourPreset(int step);

    const InspireLocks& inspireLocks() const noexcept { return locks; }
    void setInspireLock(InspireSection section, bool locked);
    void inspire(std::uint32_t seed);

private:
    void timerCallback() override;
    static BusesProperties makeBusesProperties();
    OutputLayout outputLayout() const noexcept;

    PluginState currentState();
    void applyState(const PluginState& restored);
    void publishProgression();
    void pullProgression() noexcept;
    void readMidiInput(const juce::MidiBuffer& input, const EngineSettings& settings) noexcept;
    void detectLiveChord() noexcept;
    void renderChunk(juce::AudioBuffer<float>& buffer, const EngineSettings& settings, const HostTransport& host,
                     const OutputLayout& outputs, int position, int numSamples) noexcept;
    void appendMessages(const MidiNoteMessages& notes, int position) noexcept;
    void appendControls(const MidiControlMessages& controls, int position) noexcept;
    HostTransport hostForChunk(const HostTransport& host, int position) const noexcept;
    void publishSnapshots(double blockPpq) noexcept;
    void rebuildSongPlan() noexcept;
    void publishSongPlan(const EngineSettings& settings) noexcept;
    void setSeed(int seed);
    void releaseThroughSink();
    void createStandaloneServices();
    void releaseOnGlobal(PartId part, const PartMidiRouter::HeldNotes& held) noexcept;
    static int encode(const MidiNoteMessage& note, std::uint8_t* bytes) noexcept;
    static int encode(const MidiControlMessage& control, std::uint8_t* bytes) noexcept;
    void addMidi(PartId part, const std::uint8_t* bytes, int size, int sampleOffset) noexcept;
    void feedHosted(int numSamples) noexcept;
    void filterInternal() noexcept;
    void captureNotes() noexcept;

    juce::UndoManager history;
    juce::AudioProcessorValueTreeState state;
    ParameterCache cache;
    MidiLearn learn{state};
    PerformanceEngine engine;
    SoundEngine synth;
    TripleBuffer<AnalyzedProgression> progressionBuffer;
    std::unique_ptr<TripleBuffer<SongPlan>> songPlanBuffer{};
    std::uint32_t activeRevision = 0;
    SnapshotPublisher publisher;
    ChordVoiceSnapshot snapshot{};
    juce::MidiBuffer outputMidi;
    int outputEventCount = 0;
    SeedHistory seeds;
    MidiNoteMessages messages;
    FixedVector<LeadEvent, PerformanceEngine::kMaxLeadEvents> blockLeads;
    FixedVector<LeadEvent, PerformanceEngine::kMaxLeadEvents> chunkLeads;
    std::uint8_t capturedSection = 255;

    std::array<std::uint8_t, NoteTracker::kNotes> heldInputNotes{};
    std::uint16_t lastDetectedMask = 0;
    ChordSource lastChordSource = ChordSource::Progression;

    double currentSampleRate = 44100.0;
    int preparedBlockSize = 512;

    juce::String progressionModelText;
    StateSections sections;
    std::uint32_t progressionRevision = 0;
    bool songRebuildPending = false;
    float scale = 1.0f;
    std::unique_ptr<juce::FileChooser> presetChooser;
    std::atomic<bool> releaseRequested{false};
    std::atomic<bool> programResendRequested{false};
    ReleaseSink releaseSink;
    MidiNoteMessages internalMessages;
    std::array<bool, kPartCount> hostedParts{};
    std::unique_ptr<PartMidiRouter> midiRouter;
    std::unique_ptr<HostedInstrumentRack> rack;
    std::unique_ptr<PluginScanner> scanner;
    CaptureFifo capture;
    CaptureRecorder recorder;
    CompareSlot activeSlot = CompareSlot::A;
    std::array<juce::MemoryBlock, 2> compareStates;
    PresetMetadata loadedMetadata;
    juce::File presetFile;
    juce::File factoryPresets;
    juce::File userPresets;
    InspireLocks locks{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
}
