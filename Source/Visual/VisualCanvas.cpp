#include "Visual/VisualCanvas.h"

#include "BinaryData.h"
#include "Ui/KeyboardRuler.h"
#include "Ui/MetalLookAndFeel.h"

namespace arpe
{
namespace
{
constexpr int kGlMajorVersion = 3;
constexpr int kGlMinorVersion = 2;
constexpr float kSideBelow = -1.0f;
constexpr float kSideAbove = 1.0f;
constexpr int kQuadVertices = 4;
constexpr std::array<float, kQuadVertices * VisualCanvas::kParameterComponents> kQuadCorners{-1.0f, -1.0f, 1.0f, -1.0f,
                                                                                            -1.0f, 1.0f,  1.0f, 1.0f};
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr float kDefaultBeatsPerBar = 4.0f;
constexpr float kBlackRowDarkness = 0.35f;
constexpr float kFallbackFontHeight = 15.0f;
constexpr int kFallbackPadding = 16;
constexpr int kFallbackLineHeight = 22;
constexpr int kFallbackLogLines = 6;
const juce::String kFallbackTitle{"Visual engine unavailable"};

juce::String shaderSource(const char* data, int size)
{
    return juce::String::fromUTF8(data, size);
}

void setColourUniform(GLint location, juce::Colour colour) noexcept
{
    juce::gl::glUniform3f(location, colour.getFloatRed(), colour.getFloatGreen(), colour.getFloatBlue());
}
}

struct VisualCanvas::GpuResources
{
    explicit GpuResources(const juce::OpenGLContext& context) : path(context), node(context), grid(context) {}

    juce::OpenGLShaderProgram path;
    juce::OpenGLShaderProgram node;
    juce::OpenGLShaderProgram grid;
    GLuint pathBuffer = 0;
    GLuint quadBuffer = 0;
    GLuint pathArray = 0;
    GLuint nodeArray = 0;
    GLuint gridArray = 0;

    struct
    {
        GLint startControl;
        GLint controlEnd;
        GLint colour;
        GLint viewport;
        GLint halfWidth;
        GLint dash;
    } pathUniforms{};

    struct
    {
        GLint node;
        GLint colour;
        GLint viewport;
        GLint glowExtent;
    } nodeUniforms{};

    struct
    {
        GLint viewport;
        GLint pitchLow;
        GLint pitchHigh;
        GLint chordMask;
        GLint scaleMask;
        GLint nextMask;
        GLint beatOffset;
        GLint pixelsPerBeat;
        GLint playheadX;
        GLint changeX;
        GLint beatsPerBar;
        GLint background;
        GLint blackRow;
        GLint scaleTint;
        GLint chordTint;
        GLint nextTint;
        GLint line;
    } gridUniforms{};
};

namespace
{
GLint uniform(const juce::OpenGLShaderProgram& program, const char* name) noexcept
{
    return juce::gl::glGetUniformLocation(program.getProgramID(), name);
}

bool compile(juce::OpenGLShaderProgram& program, const juce::String& vertex, const juce::String& fragment)
{
    return program.addVertexShader(vertex) && program.addFragmentShader(fragment) && program.link();
}

bool bindVertexArray(GLuint& array, GLuint buffer, const juce::OpenGLShaderProgram& program, const char* attribute)
{
    using namespace juce::gl;
    const GLint location = glGetAttribLocation(program.getProgramID(), attribute);
    if (location < 0)
        return false;

    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glEnableVertexAttribArray(static_cast<GLuint>(location));
    glVertexAttribPointer(static_cast<GLuint>(location), VisualCanvas::kParameterComponents, GL_FLOAT, GL_FALSE, 0,
                          nullptr);
    glBindVertexArray(0);
    return true;
}

GLuint staticBuffer(const float* data, std::size_t count)
{
    using namespace juce::gl;
    GLuint buffer = 0;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(float)), data, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return buffer;
}
}

const juce::String VisualCanvas::unsupportedOpenGLMessage{"OpenGL 3.2 is not available on this graphics driver"};

VisualCanvas::VisualCanvas(SnapshotPublisher& publisher, const juce::AudioProcessorValueTreeState& state)
    : snapshots(publisher), cache(state)
{
    setTitle("Visual canvas");
    setDescription("Voice paths, arpeggio and improvisation notes over the harmonic grid");
    context.setPreferredVersion({kGlMajorVersion, kGlMinorVersion});
    context.setPreferredProfile(juce::OpenGLProfile::core);
    context.setRenderer(this);
    context.setComponentPaintingEnabled(false);
    context.setContinuousRepainting(true);
    context.attachTo(*this);
}

VisualCanvas::~VisualCanvas()
{
    context.detach();
}

std::array<float, static_cast<std::size_t>(VisualCanvas::kPathVertices* VisualCanvas::kParameterComponents)>
VisualCanvas::pathParameters() noexcept
{
    std::array<float, static_cast<std::size_t>(kPathVertices * kParameterComponents)> parameters{};
    std::size_t index = 0;
    for (int step = 0; step <= kPathSteps; ++step)
    {
        const float t = static_cast<float>(step) / static_cast<float>(kPathSteps);
        for (const float side : {kSideBelow, kSideAbove})
        {
            parameters[index++] = t;
            parameters[index++] = side;
        }
    }
    return parameters;
}

void VisualCanvas::paint(juce::Graphics& g)
{
    g.fillAll(Palette::well);
    if (!hasFailed())
        return;

    auto area = getLocalBounds().reduced(kFallbackPadding);
    g.setColour(Palette::accentAmber);
    g.setFont(juce::Font(juce::FontOptions(kFallbackFontHeight, juce::Font::bold)));
    g.drawText(kFallbackTitle, area.removeFromTop(kFallbackLineHeight), juce::Justification::centredLeft);
    g.setColour(Palette::steelLight);
    g.setFont(juce::Font(juce::FontOptions(kFallbackFontHeight)));
    g.drawFittedText(failureText, area, juce::Justification::topLeft, kFallbackLogLines);
}

void VisualCanvas::resized()
{
    logicalWidth.store(getWidth());
    logicalHeight.store(getHeight());
}

void VisualCanvas::setRenderingActive(bool shouldRender)
{
    if (shouldRender == renderingActive || hasFailed())
        return;
    renderingActive = shouldRender;
    context.setContinuousRepainting(shouldRender);
}

bool VisualCanvas::supportsRequiredOpenGL() const noexcept
{
    using namespace juce::gl;
    const bool hasEntryPoints = glCreateShader != nullptr && glShaderSource != nullptr && glCompileShader != nullptr &&
                                glCreateProgram != nullptr && glLinkProgram != nullptr && glUseProgram != nullptr &&
                                glGetUniformLocation != nullptr && glGetAttribLocation != nullptr &&
                                glUniform4fv != nullptr && glGenBuffers != nullptr && glBufferData != nullptr &&
                                glGenVertexArrays != nullptr && glBindVertexArray != nullptr &&
                                glVertexAttribPointer != nullptr && glEnableVertexAttribArray != nullptr &&
                                glDrawArraysInstanced != nullptr && glDeleteVertexArrays != nullptr &&
                                glDeleteBuffers != nullptr;
    return hasEntryPoints && context.getVersion() >= juce::OpenGLVersion{kGlMajorVersion, kGlMinorVersion};
}

void VisualCanvas::newOpenGLContextCreated()
{
    if (!supportsRequiredOpenGL())
    {
        fail(unsupportedOpenGLMessage);
        return;
    }

    if (!createResources())
        openGLContextClosing();
}

bool VisualCanvas::createResources()
{
    using namespace juce::gl;
    gpu = std::make_unique<GpuResources>(context);

    const std::pair<juce::OpenGLShaderProgram*, std::pair<juce::String, juce::String>> programs[] = {
        {&gpu->path,
         {shaderSource(ArpeAssets::path_vert, ArpeAssets::path_vertSize),
          shaderSource(ArpeAssets::path_frag, ArpeAssets::path_fragSize)}},
        {&gpu->node,
         {shaderSource(ArpeAssets::node_vert, ArpeAssets::node_vertSize),
          shaderSource(ArpeAssets::node_frag, ArpeAssets::node_fragSize)}},
        {&gpu->grid,
         {shaderSource(ArpeAssets::grid_vert, ArpeAssets::grid_vertSize),
          shaderSource(ArpeAssets::grid_frag, ArpeAssets::grid_fragSize)}}};

    for (const auto& [program, sources] : programs)
    {
        if (!compile(*program, sources.first, sources.second))
        {
            fail(program->getLastError());
            return false;
        }
    }

    const auto parameters = pathParameters();
    gpu->pathBuffer = staticBuffer(parameters.data(), parameters.size());
    gpu->quadBuffer = staticBuffer(kQuadCorners.data(), kQuadCorners.size());

    if (!bindVertexArray(gpu->pathArray, gpu->pathBuffer, gpu->path, "aParameter") ||
        !bindVertexArray(gpu->nodeArray, gpu->quadBuffer, gpu->node, "aCorner") ||
        !bindVertexArray(gpu->gridArray, gpu->quadBuffer, gpu->grid, "aCorner"))
    {
        fail("A vertex attribute is missing from a shader program");
        return false;
    }

    gpu->pathUniforms = {uniform(gpu->path, "uStartControl"), uniform(gpu->path, "uControlEnd"),
                         uniform(gpu->path, "uColour"),       uniform(gpu->path, "uViewport"),
                         uniform(gpu->path, "uHalfWidth"),    uniform(gpu->path, "uDash")};
    gpu->nodeUniforms = {uniform(gpu->node, "uNode"), uniform(gpu->node, "uColour"), uniform(gpu->node, "uViewport"),
                         uniform(gpu->node, "uGlowExtent")};
    gpu->gridUniforms = {uniform(gpu->grid, "uViewport"),     uniform(gpu->grid, "uPitchLow"),
                         uniform(gpu->grid, "uPitchHigh"),    uniform(gpu->grid, "uChordMask"),
                         uniform(gpu->grid, "uScaleMask"),    uniform(gpu->grid, "uNextMask"),
                         uniform(gpu->grid, "uBeatOffset"),   uniform(gpu->grid, "uPixelsPerBeat"),
                         uniform(gpu->grid, "uPlayheadX"),    uniform(gpu->grid, "uChangeX"),
                         uniform(gpu->grid, "uBeatsPerBar"),  uniform(gpu->grid, "uBackground"),
                         uniform(gpu->grid, "uBlackRow"),     uniform(gpu->grid, "uScaleTint"),
                         uniform(gpu->grid, "uChordTint"),    uniform(gpu->grid, "uNextTint"),
                         uniform(gpu->grid, "uLine")};
    return true;
}

void VisualCanvas::openGLContextClosing()
{
    using namespace juce::gl;
    if (gpu == nullptr)
        return;

    for (GLuint* array : {&gpu->pathArray, &gpu->nodeArray, &gpu->gridArray})
        if (*array != 0)
            glDeleteVertexArrays(1, array);
    for (GLuint* buffer : {&gpu->pathBuffer, &gpu->quadBuffer})
        if (*buffer != 0)
            glDeleteBuffers(1, buffer);
    gpu.reset();
}

void VisualCanvas::fail(const juce::String& log)
{
    failureText = log;
    failed.store(true);
    juce::MessageManager::callAsync([safe = self] {
        if (safe != nullptr)
            safe->showFallback();
    });
}

void VisualCanvas::showFallback()
{
    context.detach();
    repaint();
}

void VisualCanvas::ingestNotes() noexcept
{
    auto& queue = snapshots.noteQueue();
    for (int count = queue.pop(noteChunk.data(), kNoteChunk); count > 0;
         count = queue.pop(noteChunk.data(), kNoteChunk))
        for (int index = 0; index < count; ++index)
            scene.addNote(noteChunk[static_cast<std::size_t>(index)]);
}

void VisualCanvas::renderOpenGL()
{
    using namespace juce::gl;
    if (gpu == nullptr || hasFailed())
        return;

    const auto renderScale = static_cast<float>(context.getRenderingScale());
    const float width = static_cast<float>(logicalWidth.load()) * renderScale;
    const float height = static_cast<float>(logicalHeight.load()) * renderScale;
    if (width <= 0.0f || height <= 0.0f)
        return;

    const double now = juce::Time::getMillisecondCounterHiRes() / kMillisecondsPerSecond;
    if (snapshots.pullForCanvas())
        snapshotSeconds = now;
    const auto& snapshot = snapshots.canvasSnapshot();
    const double playhead = scene.follow(SnapshotPublisher::extrapolatedPpq(snapshot, now - snapshotSeconds));
    ingestNotes();

    const auto settings = cache.build();
    const auto axis =
        PitchAxis::fromRanges(settings.voicing.low, settings.voicing.high, settings.improv.low, settings.improv.high);
    pitchRange.setTarget(static_cast<float>(axis.low), static_cast<float>(axis.high));
    pitchRange.advance(frameSeconds > 0.0 ? now - frameSeconds : 0.0);
    frameSeconds = now;

    const ViewTransform transform(width, height, playhead, pitchRange.low(), pitchRange.high());
    scene.build(snapshot, transform, renderScale);

    glViewport(0, 0, juce::roundToInt(width), juce::roundToInt(height));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    drawGrid(scene.grid(), width, height, snapshot.beatsPerBar > 0.0f ? snapshot.beatsPerBar : kDefaultBeatsPerBar);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for (const auto& command : scene.commands())
    {
        if (command.count == 0)
            continue;
        if (command.kind == DrawKind::Paths)
            drawPaths(command, width, height);
        else
            drawNodes(command, width, height);
    }

    glBindVertexArray(0);
    glUseProgram(0);
    frames.fetch_add(1);
}

void VisualCanvas::drawGrid(const GridState& grid, float width, float height, float beatsPerBar) noexcept
{
    using namespace juce::gl;
    const auto& uniforms = gpu->gridUniforms;
    gpu->grid.use();
    glUniform2f(uniforms.viewport, width, height);
    glUniform1f(uniforms.pitchLow, grid.pitchLow);
    glUniform1f(uniforms.pitchHigh, grid.pitchHigh);
    glUniform1i(uniforms.chordMask, grid.chordMask);
    glUniform1i(uniforms.scaleMask, grid.scaleMask);
    glUniform1i(uniforms.nextMask, grid.nextMask);
    glUniform1f(uniforms.beatOffset, grid.beatOffset);
    glUniform1f(uniforms.pixelsPerBeat, grid.pixelsPerBeat);
    glUniform1f(uniforms.playheadX, grid.playheadX);
    glUniform1f(uniforms.changeX, grid.changeX);
    glUniform1f(uniforms.beatsPerBar, beatsPerBar);
    setColourUniform(uniforms.background, Palette::well);
    setColourUniform(uniforms.blackRow, Palette::well.darker(kBlackRowDarkness));
    setColourUniform(uniforms.scaleTint, Palette::steelMid);
    setColourUniform(uniforms.chordTint, Palette::accentAmber);
    setColourUniform(uniforms.nextTint, Palette::targetGreen);
    setColourUniform(uniforms.line, Palette::steelMid);
    glBindVertexArray(gpu->gridArray);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, kQuadVertices);
}

void VisualCanvas::drawPaths(const DrawCommand& command, float width, float height) noexcept
{
    using namespace juce::gl;
    const auto& uniforms = gpu->pathUniforms;
    gpu->path.use();
    glBindVertexArray(gpu->pathArray);
    glUniform2f(uniforms.viewport, width, height);
    glUniform1f(uniforms.halfWidth, command.halfWidth);
    glUniform1f(uniforms.dash, command.dash);

    const int last = command.first + command.count;
    for (int first = command.first; first < last; first += kPathBatch)
    {
        const int count = std::min(kPathBatch, last - first);
        for (int index = 0; index < count; ++index)
        {
            const auto& instance = scene.paths()[first + index];
            const auto offset = static_cast<std::size_t>(index * kVectorComponents);
            const auto& curve = instance.curve;
            std::copy_n(std::array{curve.start.x, curve.start.y, curve.startControl.x, curve.startControl.y}.data(),
                        kVectorComponents, firstUniforms.data() + offset);
            std::copy_n(std::array{curve.endControl.x, curve.endControl.y, curve.end.x, curve.end.y}.data(),
                        kVectorComponents, secondUniforms.data() + offset);
            std::copy_n(std::array{instance.colour.red, instance.colour.green, instance.colour.blue,
                                   instance.colour.alpha}
                            .data(),
                        kVectorComponents, colourUniforms.data() + offset);
        }
        glUniform4fv(uniforms.startControl, count, firstUniforms.data());
        glUniform4fv(uniforms.controlEnd, count, secondUniforms.data());
        glUniform4fv(uniforms.colour, count, colourUniforms.data());
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, kPathVertices, count);
    }
}

void VisualCanvas::drawNodes(const DrawCommand& command, float width, float height) noexcept
{
    using namespace juce::gl;
    const auto& uniforms = gpu->nodeUniforms;
    gpu->node.use();
    glBindVertexArray(gpu->nodeArray);
    glUniform2f(uniforms.viewport, width, height);
    glUniform1f(uniforms.glowExtent, VisualScene::kNodeGlowExtent);

    const int last = command.first + command.count;
    for (int first = command.first; first < last; first += kNodeBatch)
    {
        const int count = std::min(kNodeBatch, last - first);
        for (int index = 0; index < count; ++index)
        {
            const auto& node = scene.nodes()[first + index];
            const auto offset = static_cast<std::size_t>(index * kVectorComponents);
            std::copy_n(std::array{node.x, node.y, node.radius, node.ring}.data(), kVectorComponents,
                        firstUniforms.data() + offset);
            std::copy_n(std::array{node.colour.red, node.colour.green, node.colour.blue, node.colour.alpha}.data(),
                        kVectorComponents, colourUniforms.data() + offset);
        }
        glUniform4fv(uniforms.node, count, firstUniforms.data());
        glUniform4fv(uniforms.colour, count, colourUniforms.data());
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, kQuadVertices, count);
    }
}
}
