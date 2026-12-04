#pragma once

#include <array>
#include <atomic>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_opengl/juce_opengl.h>

#include "Plugin/ParameterCache.h"
#include "Plugin/SnapshotPublisher.h"
#include "Visual/ViewTransform.h"
#include "Visual/VisualScene.h"

namespace arpe
{
class VisualCanvas final : public juce::Component, private juce::OpenGLRenderer
{
public:
    static constexpr int kVectorComponents = 4;
    static constexpr int kParameterComponents = 2;
    static constexpr int kStripSides = 2;
    static constexpr int kPathBatch = 64;
    static constexpr int kNodeBatch = 128;
    static constexpr int kPathSteps = 64;
    static constexpr int kPathVertices = (kPathSteps + 1) * kStripSides;
    static constexpr int kNoteChunk = 64;

    VisualCanvas(SnapshotPublisher& publisher, const juce::AudioProcessorValueTreeState& state);
    ~VisualCanvas() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void setRenderingActive(bool shouldRender);
    bool isRenderingActive() const noexcept { return renderingActive; }
    bool hasFailed() const noexcept { return failed.load(); }
    const juce::String& failureLog() const noexcept { return failureText; }
    int renderedFrames() const noexcept { return frames.load(); }

    static std::array<float, static_cast<std::size_t>(kPathVertices * kParameterComponents)> pathParameters() noexcept;
    static const juce::String unsupportedOpenGLMessage;

private:
    struct GpuResources;

    void newOpenGLContextCreated() override;
    void renderOpenGL() override;
    void openGLContextClosing() override;

    bool supportsRequiredOpenGL() const noexcept;
    bool createResources();
    void fail(const juce::String& log);
    void showFallback();
    void ingestNotes() noexcept;
    void drawGrid(const GridState& grid, float width, float height, float beatsPerBar) noexcept;
    void drawPaths(const DrawCommand& command, float width, float height) noexcept;
    void drawNodes(const DrawCommand& command, float width, float height) noexcept;

    SnapshotPublisher& snapshots;
    ParameterCache cache;
    juce::OpenGLContext context;
    std::unique_ptr<GpuResources> gpu;
    VisualScene scene;
    PitchRangeSmoother pitchRange;
    std::array<NoteVisualEvent, kNoteChunk> noteChunk{};
    std::array<float, static_cast<std::size_t>(kNodeBatch * kVectorComponents)> firstUniforms{};
    std::array<float, static_cast<std::size_t>(kNodeBatch * kVectorComponents)> secondUniforms{};
    std::array<float, static_cast<std::size_t>(kNodeBatch * kVectorComponents)> colourUniforms{};
    std::atomic<int> logicalWidth{0};
    std::atomic<int> logicalHeight{0};
    std::atomic<bool> failed{false};
    std::atomic<int> frames{0};
    juce::String failureText;
    juce::Component::SafePointer<VisualCanvas> self{this};
    double snapshotSeconds = 0.0;
    double frameSeconds = 0.0;
    bool renderingActive = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VisualCanvas)
};
}
