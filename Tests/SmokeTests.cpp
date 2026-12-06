#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <vector>

#include "Core/FixedVector.h"
#include "Core/Random.h"
#include "Core/Theory/Note.h"
#include "Core/TripleBuffer.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/AboutPanel.h"
#include "Ui/ImprovPanel.h"
#include "Ui/MetalLookAndFeel.h"
#include "Ui/PluginEditor.h"
#include "Ui/SongTab.h"
#include "Plugin/Parameters.h"
#include "Plugin/StateSerializer.h"
#include "Core/Theory/Chord.h"
#include "Ui/PluginEditor.h"

namespace
{
struct StressPayload
{
    std::uint64_t sequence;
    std::array<std::uint64_t, 8> values;
    std::uint64_t checksum;
};

constexpr std::uint64_t kChecksumMultiplier = 0x100000001b3ULL;

std::uint64_t checksumOf(const StressPayload& payload)
{
    std::uint64_t checksum = payload.sequence * kChecksumMultiplier;
    for (const auto value : payload.values)
        checksum = (checksum ^ value) * kChecksumMultiplier;
    return checksum;
}
}

static_assert(std::is_trivially_copyable_v<arpe::FixedVector<int, 4>>);

TEST_CASE("pitch class wraps negative and positive notes", "[smoke]")
{
    CHECK(arpe::pitchClassOf(60) == 0);
    CHECK(arpe::pitchClassOf(61) == 1);
    CHECK(arpe::pitchClassOf(-1) == 11);
}

TEST_CASE("fixed vector refuses values past its capacity", "[smoke]")
{
    arpe::FixedVector<int, 3> values;
    CHECK(values.push_back(1));
    CHECK(values.push_back(2));
    CHECK(values.push_back(3));
    CHECK_FALSE(values.push_back(4));
    CHECK(values.size() == 3);
    CHECK(values[1] == 2);

    int sum = 0;
    for (const int value : values)
        sum += value;
    CHECK(sum == 6);

    values.clear();
    CHECK(values.size() == 0);
    CHECK(values.begin() == values.end());
}

TEST_CASE("random sequence is reproducible from its seed", "[smoke]")
{
    arpe::Random first{42};
    arpe::Random second{42};
    arpe::Random other{43};
    int mismatches = 0;
    int collisions = 0;

    for (int index = 0; index < 1000; ++index)
    {
        const auto value = first.nextUInt64();
        mismatches += value != second.nextUInt64() ? 1 : 0;
        collisions += value == other.nextUInt64() ? 1 : 0;
    }

    CHECK(mismatches == 0);
    CHECK(collisions == 0);
}

TEST_CASE("random values stay in their ranges", "[smoke]")
{
    arpe::Random random{7};
    std::array<int, 5> hits{};
    bool floatsInRange = true;
    bool integersInRange = true;

    for (int index = 0; index < 100000; ++index)
    {
        const float value = random.nextFloat();
        floatsInRange = floatsInRange && value >= 0.0f && value < 1.0f;

        const int integer = random.nextInt(5);
        integersInRange = integersInRange && integer >= 0 && integer < 5;
        if (integer >= 0 && integer < 5)
            ++hits[static_cast<std::size_t>(integer)];
    }

    CHECK(floatsInRange);
    CHECK(integersInRange);
    for (const int count : hits)
        CHECK(count > 15000);
    CHECK(random.nextInt(0) == 0);
}

TEST_CASE("position mix is deterministic and position dependent", "[smoke]")
{
    CHECK(arpe::Random::mix(1, 2, 3) == arpe::Random::mix(1, 2, 3));
    CHECK(arpe::Random::mix(1, 2, 3) != arpe::Random::mix(1, 3, 2));
    CHECK(arpe::Random::mix(1, 2, 3) != arpe::Random::mix(2, 2, 3));
    CHECK(arpe::Random::mix(1, 2, 3) != arpe::Random::mix(1, 2, 4));
}

TEST_CASE("triple buffer never delivers a torn snapshot", "[smoke][concurrency]")
{
    constexpr std::uint64_t kPublications = 1'000'000;
    auto buffer = std::make_unique<arpe::TripleBuffer<StressPayload>>();

    std::thread producer([&buffer] {
        for (std::uint64_t sequence = 1; sequence <= kPublications; ++sequence)
        {
            StressPayload& slot = buffer->writeSlot();
            slot.sequence = sequence;
            for (std::size_t index = 0; index < slot.values.size(); ++index)
                slot.values[index] = sequence * (index + 1);
            slot.checksum = checksumOf(slot);
            buffer->publish();
        }
    });

    std::uint64_t lastSequence = 0;
    std::uint64_t tornReads = 0;
    std::uint64_t staleReads = 0;
    std::uint64_t reads = 0;

    while (lastSequence < kPublications)
    {
        if (!buffer->pull())
            continue;

        const StressPayload& snapshot = buffer->readSlot();
        tornReads += checksumOf(snapshot) != snapshot.checksum ? 1 : 0;
        staleReads += snapshot.sequence <= lastSequence ? 1 : 0;
        lastSequence = snapshot.sequence;
        ++reads;
    }

    producer.join();

    CHECK(tornReads == 0);
    CHECK(staleReads == 0);
    CHECK(reads > 0);
    CHECK(lastSequence == kPublications);
}

TEST_CASE("processor reports its identity", "[smoke]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpe::PluginProcessor processor;

    CHECK(processor.getName() == "ArpeVST Pro");
    CHECK(processor.acceptsMidi());
    CHECK(processor.producesMidi());
    CHECK_FALSE(processor.isMidiEffect());
}

TEST_CASE("editor opens at 1280 by 800", "[smoke]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpe::PluginProcessor processor;
    const std::unique_ptr<juce::AudioProcessorEditor> editor{processor.createEditorIfNeeded()};

    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == arpe::PluginEditor::kDefaultWidth);
    CHECK(editor->getHeight() == arpe::PluginEditor::kDefaultHeight);
}

namespace
{
class PanelSample final : public juce::Component
{
public:
    PanelSample(arpe::MetalLookAndFeel& theme, arpe::PanelTexture texture) : lookAndFeel(theme), panel(texture) {}

    void paint(juce::Graphics& g) override { lookAndFeel.drawPanel(g, getLocalBounds(), panel); }

private:
    arpe::MetalLookAndFeel& lookAndFeel;
    arpe::PanelTexture panel;
};

class ArtworkSample final : public juce::Component
{
public:
    explicit ArtworkSample(arpe::MetalLookAndFeel& theme) : lookAndFeel(theme) {}

    void paint(juce::Graphics& g) override
    {
        lookAndFeel.drawPanel(g, getLocalBounds(), arpe::PanelTexture::Panel);
        lookAndFeel.drawLogo(g, {16.0f, 16.0f, 96.0f, 96.0f});
        const arpe::Icon icons[] = {arpe::Icon::Play, arpe::Icon::Stop, arpe::Icon::Dice, arpe::Icon::Lock,
                                    arpe::Icon::Info};
        float x = 128.0f;
        for (const auto icon : icons)
        {
            lookAndFeel.drawIcon(g, icon, {x, 40.0f, 48.0f, 48.0f});
            x += 56.0f;
        }
    }

private:
    arpe::MetalLookAndFeel& lookAndFeel;
};

juce::File snapshotFolder()
{
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile)
        .getParentDirectory()
        .getParentDirectory()
        .getParentDirectory()
        .getChildFile("snapshots");
}

void saveSnapshot(juce::Component& component, const juce::String& name)
{
    const auto image = component.createComponentSnapshot(component.getLocalBounds());
    const auto file = snapshotFolder().getChildFile(name + ".png");
    file.deleteFile();
    juce::FileOutputStream stream{file};
    REQUIRE(stream.openedOk());
    juce::PNGImageFormat format;
    REQUIRE(format.writeImageToStream(image, stream));
}

juce::Colour averageColour(const juce::Image& image)
{
    double red = 0.0;
    double green = 0.0;
    double blue = 0.0;
    const juce::Image::BitmapData pixels{image, juce::Image::BitmapData::readOnly};
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto colour = pixels.getPixelColour(x, y);
            red += colour.getRed();
            green += colour.getGreen();
            blue += colour.getBlue();
        }
    const double count = static_cast<double>(image.getWidth() * image.getHeight());
    return juce::Colour::fromRGB(static_cast<juce::uint8>(red / count), static_cast<juce::uint8>(green / count),
                                 static_cast<juce::uint8>(blue / count));
}
}

TEST_CASE("metal theme renders every styled control", "[ui][theme]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpe::MetalLookAndFeel theme;
    REQUIRE(snapshotFolder().createDirectory());

    const float positions[] = {0.0f, 0.5f, 1.0f};
    for (const float position : positions)
    {
        juce::Slider knob;
        knob.setLookAndFeel(&theme);
        arpe::MetalLookAndFeel::configureRotary(knob);
        knob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        knob.setRange(0.0, 1.0);
        knob.setValue(position);
        knob.setSize(96, 96);
        saveSnapshot(knob, "rotary_" + juce::String(juce::roundToInt(position * 100.0f)));
        knob.setLookAndFeel(nullptr);
    }

    juce::Slider disabledKnob;
    disabledKnob.setLookAndFeel(&theme);
    arpe::MetalLookAndFeel::configureRotary(disabledKnob);
    disabledKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    disabledKnob.setValue(disabledKnob.getMaximum() * 0.3);
    disabledKnob.setEnabled(false);
    disabledKnob.setSize(96, 96);
    saveSnapshot(disabledKnob, "rotary_disabled");
    disabledKnob.setLookAndFeel(nullptr);

    juce::ComboBox combo;
    combo.setLookAndFeel(&theme);
    combo.addItemList({"Resolution Rules", "Proximity"}, 1);
    combo.setSelectedId(1);
    combo.setSize(180, 28);
    saveSnapshot(combo, "combobox");
    combo.setLookAndFeel(nullptr);

    for (const bool down : {false, true})
    {
        juce::TextButton button{"Randomise"};
        button.setLookAndFeel(&theme);
        button.setSize(120, 32);
        if (down)
            button.setState(juce::Button::buttonDown);
        saveSnapshot(button, down ? "text_button_down" : "text_button");
        button.setLookAndFeel(nullptr);
    }

    for (const bool on : {false, true})
    {
        juce::ToggleButton toggle{"Lock Seed"};
        toggle.setLookAndFeel(&theme);
        toggle.setToggleState(on, juce::dontSendNotification);
        toggle.setSize(140, 32);
        saveSnapshot(toggle, on ? "toggle_on" : "toggle_off");
        toggle.setLookAndFeel(nullptr);
    }

    const std::pair<arpe::PanelTexture, const char*> panels[] = {{arpe::PanelTexture::Panel, "panel"},
                                                                 {arpe::PanelTexture::Dark, "panel_dark"},
                                                                 {arpe::PanelTexture::Header, "panel_header"}};
    for (const auto& [texture, name] : panels)
    {
        PanelSample panel{theme, texture};
        panel.setSize(320, 160);
        saveSnapshot(panel, name);
    }

    ArtworkSample artwork{theme};
    artwork.setSize(420, 128);
    saveSnapshot(artwork, "logo_and_icons");

    CHECK(snapshotFolder().findChildFiles(juce::File::findFiles, false, "*.png").size() >= 13);
}

TEST_CASE("rotary controls travel 270 degrees", "[ui][theme]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    juce::Slider knob;
    arpe::MetalLookAndFeel::configureRotary(knob);
    const auto rotary = knob.getRotaryParameters();

    CHECK(std::abs(juce::radiansToDegrees(rotary.endAngleRadians - rotary.startAngleRadians) - 270.0f) < 0.001f);
    CHECK(rotary.stopAtEnd);
}

TEST_CASE("theme assets are decoded once and shared", "[ui][theme]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const int before = arpe::MetalAssets::decodeCount();
    {
        arpe::MetalLookAndFeel first;
        arpe::MetalLookAndFeel second;
        CHECK(arpe::MetalAssets::decodeCount() == before + 1);
        CHECK(&first.assets() == &second.assets());

        const auto& assets = first.assets();
        CHECK(assets.texture(arpe::PanelTexture::Panel).getWidth() == 512);
        CHECK(assets.texture(arpe::PanelTexture::Dark).getWidth() == 512);
        CHECK(assets.texture(arpe::PanelTexture::Header).getWidth() == 512);
        CHECK_FALSE(assets.knobCap().getDrawableBounds().isEmpty());
        CHECK_FALSE(assets.screw().getDrawableBounds().isEmpty());
        CHECK_FALSE(assets.logo().getDrawableBounds().isEmpty());
        for (const auto icon : {arpe::Icon::Play, arpe::Icon::Stop, arpe::Icon::Dice, arpe::Icon::Lock,
                                arpe::Icon::Info})
            CHECK_FALSE(assets.icon(icon).getDrawableBounds().isEmpty());
    }
}

TEST_CASE("theme text contrast is at least 4.5 to 1", "[ui][theme]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    arpe::MetalLookAndFeel theme;
    const auto& assets = theme.assets();
    const auto contrast = [](juce::Colour text, juce::Colour background) {
        return arpe::MetalLookAndFeel::contrastRatio(text, background);
    };

    for (const auto texture : {arpe::PanelTexture::Panel, arpe::PanelTexture::Dark, arpe::PanelTexture::Header})
    {
        const auto background = averageColour(assets.texture(texture));
        INFO("panel " << static_cast<int>(texture));
        CHECK(contrast(theme.textColourOn(texture), background) >= arpe::MetalLookAndFeel::kMinimumTextContrast);
    }

    const juce::Colour plateExtremes[] = {arpe::Palette::steelLight, arpe::Palette::steelMid,
                                          arpe::Palette::steelMid.darker(arpe::MetalLookAndFeel::kPressedDarkness)};
    for (const auto plate : plateExtremes)
    {
        CHECK(contrast(theme.findColour(juce::TextButton::textColourOffId), plate) >= 4.5f);
        CHECK(contrast(theme.findColour(juce::ToggleButton::textColourId), plate) >= 4.5f);
    }

    CHECK(contrast(theme.findColour(juce::ComboBox::textColourId), theme.findColour(juce::ComboBox::backgroundColourId)) >=
          4.5f);
    CHECK(contrast(theme.findColour(juce::PopupMenu::textColourId),
                   theme.findColour(juce::PopupMenu::backgroundColourId)) >= 4.5f);
    CHECK(contrast(theme.findColour(juce::PopupMenu::highlightedTextColourId),
                   theme.findColour(juce::PopupMenu::highlightedBackgroundColourId)) >= 4.5f);
    CHECK(contrast(theme.findColour(juce::Slider::textBoxTextColourId),
                   theme.findColour(juce::Slider::textBoxBackgroundColourId)) >= 4.5f);
    CHECK(std::abs(contrast(juce::Colours::black, juce::Colours::white) - 21.0f) < 0.01f);
}

namespace
{
void collectComponents(juce::Component& root, std::vector<juce::Component*>& found)
{
    for (auto* child : root.getChildren())
    {
        found.push_back(child);
        collectComponents(*child, found);
    }
}

std::vector<juce::Component*> everyComponent(arpe::PluginEditor& editor)
{
    std::vector<juce::Component*> found;
    collectComponents(editor, found);
    auto& tabs = editor.controlPanel().tabbedComponent();
    for (int index = 0; index < tabs.getNumTabs(); ++index)
    {
        auto* section = tabs.getTabContentComponent(index);
        found.push_back(section);
        collectComponents(*section, found);
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

juce::Component* findById(const std::vector<juce::Component*>& components, const juce::String& identifier)
{
    for (auto* component : components)
        if (component->getComponentID() == identifier)
            return component;
    return nullptr;
}

bool isInteractive(juce::Component* component)
{
    return dynamic_cast<juce::Slider*>(component) != nullptr || dynamic_cast<juce::ComboBox*>(component) != nullptr ||
           dynamic_cast<juce::Button*>(component) != nullptr || dynamic_cast<juce::TextEditor*>(component) != nullptr;
}

struct EditorRig
{
    EditorRig()
    {
        processor->prepareToPlay(48000.0, 512);
        editor.reset(dynamic_cast<arpe::PluginEditor*>(processor->createEditorIfNeeded()));
        REQUIRE(editor != nullptr);
    }

    ~EditorRig()
    {
        closeEditor();
        processor.reset();
    }

    void closeEditor()
    {
        if (editor != nullptr)
            processor->editorBeingDeleted(editor.get());
        editor.reset();
    }

    juce::RangedAudioParameter& parameter(const juce::String& identifier)
    {
        auto* found = processor->parameters().getParameter(identifier);
        REQUIRE(found != nullptr);
        return *found;
    }

    void playSeconds(double seconds)
    {
        juce::AudioBuffer<float> audio(2, 512);
        juce::MidiBuffer midi;
        for (int block = 0; block < static_cast<int>(seconds * 48000.0 / 512.0); ++block)
        {
            midi.clear();
            processor->processBlock(audio, midi);
        }
    }

    std::unique_ptr<arpe::PluginProcessor> processor = std::make_unique<arpe::PluginProcessor>();
    std::unique_ptr<arpe::PluginEditor> editor;
};
}

TEST_CASE("every parameter round-trips between its control and the APVTS", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    const auto components = everyComponent(*rig.editor);
    const auto& parameters = rig.processor->getParameters();
    constexpr int kEditorParameterCount = 46;
    int editorParameters = 0;

    for (auto* base : parameters)
    {
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*>(base);
        REQUIRE(parameter != nullptr);
        if (parameter->getVersionHint() != arpe::ParameterIds::kVersion)
            continue;
        ++editorParameters;
        const auto identifier = parameter->getParameterID();
        auto* control = findById(components, identifier);
        INFO("parameter " << identifier);
        REQUIRE(control != nullptr);

        if (auto* slider = dynamic_cast<juce::Slider*>(control))
        {
            const double target = parameter->convertFrom0to1(0.2f);
            slider->setValue(target, juce::sendNotificationSync);
            CHECK(std::abs(parameter->getValue() - parameter->convertTo0to1(static_cast<float>(slider->getValue()))) <
                  0.002f);
            CHECK(std::abs(slider->getValue() - target) <= slider->getInterval() + 1e-6);

            parameter->setValueNotifyingHost(0.85f);
            CHECK(std::abs(slider->getValue() - parameter->convertFrom0to1(parameter->getValue())) <
                  slider->getInterval() + 1e-3);
        }
        else if (auto* combo = dynamic_cast<juce::ComboBox*>(control))
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameter);
            REQUIRE(choice != nullptr);
            const int count = choice->choices.size();
            const int next = (choice->getIndex() + 1) % count;
            combo->setSelectedItemIndex(next, juce::sendNotificationSync);
            CHECK(choice->getIndex() == next);

            const int other = (next + 1) % count;
            choice->setValueNotifyingHost(choice->convertTo0to1(static_cast<float>(other)));
            CHECK(combo->getSelectedItemIndex() == other);
        }
        else if (auto* button = dynamic_cast<juce::Button*>(control))
        {
            const bool before = parameter->getValue() >= 0.5f;
            button->setToggleState(!before, juce::sendNotificationSync);
            CHECK((parameter->getValue() >= 0.5f) == !before);

            parameter->setValueNotifyingHost(before ? 1.0f : 0.0f);
            CHECK(button->getToggleState() == before);
        }
        else
        {
            FAIL("unsupported control type");
        }
    }

    CHECK(editorParameters == kEditorParameterCount);
}

TEST_CASE("editor layout matches the design grid and scales uniformly", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    auto& editor = *rig.editor;

    CHECK(arpe::PluginEditor::headerArea == juce::Rectangle<int>(0, 0, 1280, 72));
    CHECK(arpe::PluginEditor::controlArea == juce::Rectangle<int>(0, 72, 300, 728));
    CHECK(arpe::PluginEditor::chordStripArea == juce::Rectangle<int>(300, 72, 560, 48));
    CHECK(arpe::PluginEditor::legendArea == juce::Rectangle<int>(860, 72, 420, 48));
    CHECK(arpe::PluginEditor::rulerArea == juce::Rectangle<int>(300, 120, 56, 480));
    CHECK(arpe::PluginEditor::canvasArea == juce::Rectangle<int>(356, 120, 924, 480));
    CHECK(arpe::PluginEditor::voicePathArea == juce::Rectangle<int>(300, 600, 980, 88));
    CHECK(arpe::PluginEditor::progressionArea == juce::Rectangle<int>(300, 688, 980, 112));
    CHECK(editor.headerBar().getBounds() == arpe::PluginEditor::headerArea);
    CHECK(editor.controlPanel().getBounds() == arpe::PluginEditor::controlArea);
    CHECK(editor.chordStrip().getBounds() == arpe::PluginEditor::chordStripArea);
    CHECK(editor.partLegend().getBounds() == arpe::PluginEditor::legendArea);
    CHECK(editor.keyboardRuler().getBounds() == arpe::PluginEditor::rulerArea);
    CHECK(editor.voicePathPanel().getBounds() == arpe::PluginEditor::voicePathArea);
    CHECK(editor.progressionEditor().getBounds() == arpe::PluginEditor::progressionArea);

    auto* constrainer = editor.getConstrainer();
    REQUIRE(constrainer != nullptr);
    CHECK(editor.isResizable());
    CHECK(constrainer->getFixedAspectRatio() == 1.6);
    CHECK(constrainer->getMinimumWidth() == 960);
    CHECK(constrainer->getMinimumHeight() == 600);
    CHECK(constrainer->getMaximumWidth() == 2560);
    CHECK(constrainer->getMaximumHeight() == 1600);

    editor.setSize(1920, 1200);
    CHECK(editor.scale() == 1.5f);
    CHECK(editor.content().getTransform().mat00 == 1.5f);
    CHECK(rig.processor->uiScale() == 1.5f);

    rig.closeEditor();
    rig.editor.reset(dynamic_cast<arpe::PluginEditor*>(rig.processor->createEditorIfNeeded()));
    REQUIRE(rig.editor != nullptr);
    CHECK(rig.editor->getWidth() == 1920);
    CHECK(rig.editor->getHeight() == 1200);
}

TEST_CASE("visual canvas owns the canvas area alone and pauses when hidden", "[ui][editor][visual]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    auto& editor = *rig.editor;
    auto& canvas = editor.visualCanvas();

    CHECK(canvas.getBounds() == arpe::PluginEditor::canvasArea);
    CHECK(canvas.getParentComponent() == &editor.content());
    CHECK(canvas.getNumChildComponents() == 0);
    for (auto* child : editor.content().getChildren())
        if (child != &canvas)
            CHECK_FALSE(child->getBounds().intersects(arpe::PluginEditor::canvasArea));

    REQUIRE_FALSE(editor.isShowing());
    editor.refresh();
    CHECK_FALSE(canvas.isRenderingActive());
    canvas.setRenderingActive(true);
    CHECK(canvas.isRenderingActive());
    CHECK_FALSE(canvas.hasFailed());
}

TEST_CASE("visual engine renders on screen or falls back when OpenGL 3.2 is missing", "[ui][editor][visual]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    auto& editor = *rig.editor;
    rig.parameter(arpe::ParameterIds::play).setValueNotifyingHost(1.0f);
    rig.playSeconds(2.0);

    editor.setVisible(true);
    editor.addToDesktop(juce::ComponentPeer::windowHasTitleBar);
    constexpr int kPollMilliseconds = 50;
    constexpr int kMaximumPolls = 60;
    constexpr int kWantedFrames = 3;
    constexpr int kPollsAfterFailure = 10;
    struct FrameWatcher final : juce::Timer
    {
        explicit FrameWatcher(const arpe::VisualCanvas& watched) : canvas(watched) {}
        void timerCallback() override
        {
            ++polls;
            failedPolls += canvas.hasFailed() ? 1 : 0;
            if (canvas.renderedFrames() >= kWantedFrames || failedPolls >= kPollsAfterFailure || polls >= kMaximumPolls)
                juce::MessageManager::getInstance()->stopDispatchLoop();
        }
        const arpe::VisualCanvas& canvas;
        int polls = 0;
        int failedPolls = 0;
    } watcher{editor.visualCanvas()};
    watcher.startTimer(kPollMilliseconds);
    juce::MessageManager::getInstance()->runDispatchLoop();
    watcher.stopTimer();

    const auto& canvas = editor.visualCanvas();
    INFO(canvas.failureLog());
    if (canvas.hasFailed())
    {
        CHECK(canvas.failureLog() == arpe::VisualCanvas::unsupportedOpenGLMessage);
        CHECK(canvas.renderedFrames() == 0);
        WARN("OpenGL 3.2 is not available on this machine: the canvas shows its fallback view");
    }
    else
    {
        CHECK(canvas.renderedFrames() >= kWantedFrames);
    }
    editor.removeFromDesktop();
}

TEST_CASE("every control has a title, a tooltip and keyboard focus", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    REQUIRE(rig.editor->progressionEditor().tileCount() == 4);
    int controls = 0;

    for (auto* component : everyComponent(*rig.editor))
    {
        if (!isInteractive(component))
            continue;
        if (component->getParentComponent() != nullptr &&
            dynamic_cast<juce::Slider*>(component->getParentComponent()) != nullptr)
            continue;

        ++controls;
        INFO("control " << component->getComponentID() << " " << component->getName());
        CHECK(component->getTitle().isNotEmpty());
        CHECK((component->getWantsKeyboardFocus() || !component->isEnabled()));
        auto* tooltip = dynamic_cast<juce::TooltipClient*>(component);
        REQUIRE(tooltip != nullptr);
        CHECK(tooltip->getTooltip().isNotEmpty());
    }

    CHECK(controls > 60);
    CHECK(rig.editor->isKeyboardFocusContainer());

    rig.editor->progressionEditor().selectTile(0);
    for (auto* component : everyComponent(*rig.editor))
        if (isInteractive(component) && component->getParentComponent() == &rig.editor->progressionEditor())
            CHECK(component->getWantsKeyboardFocus());
}

TEST_CASE("knobs reset on double-click, adjust finely and follow the wheel", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    const auto components = everyComponent(*rig.editor);

    for (const char* identifier : {arpe::ParameterIds::temperature, arpe::ParameterIds::density,
                                   arpe::ParameterIds::volume, arpe::ParameterIds::bpm})
    {
        auto* slider = dynamic_cast<juce::Slider*>(findById(components, identifier));
        REQUIRE(slider != nullptr);
        auto& parameter = rig.parameter(identifier);
        CHECK(slider->isDoubleClickReturnEnabled());
        CHECK(std::abs(slider->getDoubleClickReturnValue() -
                       parameter.convertFrom0to1(parameter.getDefaultValue())) < 1e-4);
        CHECK(slider->isScrollWheelEnabled());
    }

    auto* knob = dynamic_cast<juce::Slider*>(findById(components, arpe::ParameterIds::density));
    CHECK(knob->getVelocityModeIsSwappable());
    CHECK(knob->getVelocitySensitivity() < 1.0);
    CHECK_FALSE(knob->getVelocityBasedMode());
}

TEST_CASE("space toggles play in the standalone app only", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    {
        EditorRig plugin;
        CHECK_FALSE(plugin.editor->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
        CHECK(plugin.parameter(arpe::ParameterIds::play).getValue() == 0.0f);
    }

    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
    EditorRig standalone;
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);

    CHECK(standalone.editor->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK(standalone.parameter(arpe::ParameterIds::play).getValue() == 1.0f);
    CHECK(standalone.editor->keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK(standalone.parameter(arpe::ParameterIds::play).getValue() == 0.0f);
    CHECK(standalone.parameter(arpe::ParameterIds::synthOn).getValue() == 1.0f);
}

TEST_CASE("the refresh timer shows chords, lit keys and voice motion", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    rig.parameter(arpe::ParameterIds::play).setValueNotifyingHost(1.0f);
    rig.playSeconds(2.2);
    rig.editor->refresh();

    CHECK(rig.editor->chordStrip().currentName() == "G7");
    CHECK(rig.editor->chordStrip().previousName() == "-");
    CHECK(rig.editor->chordStrip().nextName() == "Cmaj7");
    CHECK(rig.editor->chordStrip().progress() < 0.5f);

    rig.playSeconds(2.0);
    rig.editor->refresh();
    CHECK(rig.editor->chordStrip().previousName() == "G7");
    CHECK(rig.editor->chordStrip().currentName() == "Cmaj7");

    const auto& axis = rig.editor->keyboardRuler().axis();
    CHECK(axis.low == 46);
    CHECK(axis.high == 98);
    CHECK(rig.editor->keyboardRuler().chordMask() == arpe::pitchClassMask({0, 0, arpe::ChordQuality::Major7}));

    for (int voice = 0; voice < 8; ++voice)
    {
        INFO("voice " << voice);
        CHECK(rig.editor->voicePathPanel().isVoiceEnabled(voice) == (voice < 4));
        CHECK((rig.editor->voicePathPanel().motionText(voice) != "-") == (voice < 4));
    }
}

TEST_CASE("progression editor applies, highlights errors and edits tiles", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    auto& editor = rig.editor->progressionEditor();

    editor.textField().setText("Cmaj7 H7 G7");
    CHECK_FALSE(editor.apply());
    CHECK(editor.errorText().contains("H7"));
    CHECK(editor.textField().getHighlightedRegion() == juce::Range<int>(6, 8));
    CHECK(rig.processor->progressionText() == "Dm7 G7 Cmaj7 A7b9");

    editor.textField().setText("Am F C G");
    CHECK(editor.apply());
    CHECK(editor.errorText().isEmpty());
    CHECK(rig.processor->progressionText() == "Am F C G");
    REQUIRE(editor.tileCount() == 4);

    editor.selectTile(1);
    CHECK(editor.tile(1).getToggleState());
    editor.changeSelectedLength(arpe::ProgressionEditor::kLengthStep);
    CHECK(rig.processor->progressionText() == "Am F:5 C G");
    editor.changeSelectedLength(-arpe::ProgressionEditor::kLengthStep);
    editor.changeSelectedLength(-arpe::ProgressionEditor::kLengthStep);
    CHECK(rig.processor->progressionText() == "Am F:3 C G");
    editor.deleteSelected();
    CHECK(rig.processor->progressionText() == "Am C G");
    CHECK(editor.tileCount() == 3);

    const auto components = everyComponent(*rig.editor);
    juce::ComboBox* factory = nullptr;
    for (auto* component : components)
        if (component->getTitle() == "Factory progressions")
            factory = dynamic_cast<juce::ComboBox*>(component);
    REQUIRE(factory != nullptr);
    factory->setSelectedId(2, juce::sendNotificationSync);
    CHECK(rig.processor->progressionText() ==
          arpe::StateSerializer::canonicalProgression(arpe::kFactoryProgressions[1].text));
    CHECK(editor.textField().getText() == rig.processor->progressionText());
}

TEST_CASE("header panic releases notes and about shows the owner notice", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    rig.parameter(arpe::ParameterIds::play).setValueNotifyingHost(1.0f);
    rig.playSeconds(1.0);

    auto* panic = dynamic_cast<juce::Button*>(findById(everyComponent(*rig.editor), "panic"));
    REQUIRE(panic != nullptr);
    REQUIRE(panic->onClick != nullptr);
    panic->onClick();

    juce::AudioBuffer<float> audio(2, 512);
    juce::MidiBuffer midi;
    rig.processor->processBlock(audio, midi);
    int releasesAtStart = 0;
    for (const auto metadata : midi)
        releasesAtStart += metadata.samplePosition == 0 && metadata.getMessage().isNoteOff() ? 1 : 0;
    CHECK(releasesAtStart > 0);

    CHECK(arpe::AboutPanel::copyrightLine == "Copyright (c) 2026 Patrick JAILLET - MetaGLSL");
    CHECK(arpe::AboutPanel::versionText() == "Version 2.1.0");
    CHECK(arpe::AboutPanel::licenseSummary().contains("Free Source-Available License"));
    CHECK(arpe::AboutPanel::thirdPartyNotices().contains("JUCE"));
    CHECK(arpe::AboutPanel::thirdPartyNotices().contains("VST3 SDK"));

    rig.editor->showAbout();
    rig.closeEditor();
}

TEST_CASE("editor snapshot renders the full layout", "[ui][editor]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    rig.parameter(arpe::ParameterIds::play).setValueNotifyingHost(1.0f);
    rig.playSeconds(3.0);
    rig.editor->refresh();
    REQUIRE(snapshotFolder().createDirectory());
    saveSnapshot(*rig.editor, "editor");
    arpe::AboutPanel about{dynamic_cast<arpe::MetalLookAndFeel&>(rig.editor->getLookAndFeel())};
    about.setLookAndFeel(&rig.editor->getLookAndFeel());
    saveSnapshot(about, "about");
    about.setLookAndFeel(nullptr);
}

namespace
{
arpe::ImprovPanel& improvPanelOf(arpe::PluginEditor& editor)
{
    auto& tabs = editor.controlPanel().tabbedComponent();
    for (int index = 0; index < tabs.getNumTabs(); ++index)
        if (auto* tab = dynamic_cast<arpe::ImprovTab*>(tabs.getTabContentComponent(index)))
            return tab->panel();
    FAIL("no improv tab");
    throw std::logic_error("unreachable");
}

std::vector<std::pair<std::int64_t, int>> improvNotesFor(arpe::PluginProcessor& source)
{
    juce::MemoryBlock state;
    source.getStateInformation(state);
    arpe::PluginProcessor processor;
    processor.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    processor.prepareToPlay(48000.0, 512);
    const auto set = [&](const char* identifier, float value) {
        auto* parameter = processor.parameters().getParameter(identifier);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };
    set(arpe::ParameterIds::play, 1.0f);
    set(arpe::ParameterIds::hostSync, 0.0f);
    set(arpe::ParameterIds::voicesOn, 0.0f);
    set(arpe::ParameterIds::arpOn, 0.0f);
    set(arpe::ParameterIds::improvOn, 1.0f);

    std::vector<std::pair<std::int64_t, int>> notes;
    juce::AudioBuffer<float> audio(2, 512);
    juce::MidiBuffer midi;
    std::int64_t position = 0;
    for (int block = 0; block < 750; ++block)
    {
        midi.clear();
        processor.processBlock(audio, midi);
        for (const auto metadata : midi)
            if (metadata.getMessage().isNoteOn())
                notes.emplace_back(position + metadata.samplePosition, metadata.getMessage().getNoteNumber());
        position += 512;
    }
    return notes;
}
}

TEST_CASE("the song tab constructs and exposes its controls", "[ui][editor][song]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    auto& tabs = rig.editor->controlPanel().tabbedComponent();
    arpe::SongTab* song = nullptr;
    for (int index = 0; index < tabs.getNumTabs(); ++index)
        if (auto* tab = dynamic_cast<arpe::SongTab*>(tabs.getTabContentComponent(index)))
            song = tab;
    REQUIRE(song != nullptr);
    CHECK(song->getTitle() == "Song");
    std::vector<juce::Component*> components;
    collectComponents(*song, components);
    int interactive = 0;
    for (auto* component : components)
        if (isInteractive(component))
        {
            ++interactive;
            CHECK(component->getTitle().isNotEmpty());
        }
    CHECK(interactive > 20);
}

TEST_CASE("timeline blocks cover the component width proportionally", "[ui][song][timeline]")
{
    arpe::Random random{31415};
    for (int run = 0; run < 50; ++run)
    {
        arpe::SongPlan plan;
        int bars = 0;
        for (int section = 0; section < 8; ++section)
        {
            arpe::SongSection row{};
            row.type = static_cast<arpe::SectionType>(section);
            row.bars = static_cast<std::uint16_t>(1 + random.nextInt(16));
            plan.sections.push_back(row);
            bars += row.bars;
        }
        plan.totalBars = static_cast<std::uint16_t>(bars);
        constexpr int kWidth = 800;
        const auto blocks = arpe::SongTimeline::blocksOf(plan, kWidth);
        REQUIRE_FALSE(blocks.empty());
        int last = 0;
        int sum = 0;
        for (const auto& block : blocks)
        {
            CHECK(block.x >= last);
            CHECK(block.width >= 1);
            sum += block.width;
            last = block.x + block.width;
        }
        CHECK(sum >= kWidth - arpe::kSectionTypeCount);
    }
}

TEST_CASE("the improv panel shows every improvisation control by title", "[ui][editor][improv]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    const auto components = everyComponent(*rig.editor);
    const auto findByTitle = [&](const juce::String& title) {
        return std::any_of(components.begin(), components.end(), [&](juce::Component* component) {
            return isInteractive(component) && component->getTitle() == title;
        });
    };

    juce::StringArray identifiers;
    identifiers.addArray(arpe::ImprovPanel::generalParameters());
    identifiers.addArray(arpe::ImprovPanel::characterParameters());
    identifiers.addArray(arpe::ImprovPanel::shapeParameters());
    identifiers.addArray(arpe::ImprovPanel::rangeParameters());
    identifiers.addArray(arpe::ImprovPanel::interactionParameters());
    identifiers.addArray(arpe::ImprovPanel::seedParameters());
    CHECK(identifiers.size() == 32);
    for (const auto& identifier : identifiers)
    {
        const auto title = rig.parameter(identifier).getName(64);
        INFO("parameter " << identifier << " titled " << title);
        CHECK(findByTitle(title));
        CHECK(findById(components, identifier) != nullptr);
    }
    CHECK(findByTitle("New Idea"));
    for (int index = 1; index <= arpe::SeedHistory::kCapacity; ++index)
        CHECK(findByTitle("Seed history " + juce::String(index)));
    CHECK(findById(components, "improvRangeKeyboard") != nullptr);

    auto& keyboard = improvPanelOf(*rig.editor).rangeKeyboard();
    CHECK(keyboard.low() == 60);
    CHECK(keyboard.high() == 96);
    CHECK(keyboard.noteAt(keyboard.keyLeft(72) + 0.5f) == 72);
}

TEST_CASE("seed history stores the last 32 song seeds", "[song][seed]")
{
    arpe::SeedHistory history;
    for (int seed = 1; seed <= 40; ++seed)
        history.push(seed);
    CHECK(history.size() == arpe::SeedHistory::kCapacity);
    CHECK(history.at(0) == 40);
    CHECK(history.at(arpe::SeedHistory::kCapacity - 1) == 9);
}

TEST_CASE("new idea changes the phrase and recalling the seed restores it", "[ui][editor][improv]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    EditorRig rig;
    auto& panel = improvPanelOf(*rig.editor);
    const int original = rig.processor->currentSeed();
    const auto before = improvNotesFor(*rig.processor);
    REQUIRE(before.size() > 10);

    panel.newIdeaButton().onClick();
    const int fresh = rig.processor->currentSeed();
    CHECK(fresh != original);
    REQUIRE(rig.processor->seedHistory().size() == 1);
    CHECK(rig.processor->seedHistory().at(0) == original);
    CHECK(panel.historyButton(0).getButtonText() == juce::String(original));
    CHECK(panel.historyButton(0).isEnabled());
    CHECK_FALSE(panel.historyButton(1).isEnabled());
    const auto changed = improvNotesFor(*rig.processor);
    CHECK(changed != before);

    panel.historyButton(0).onClick();
    CHECK(rig.processor->currentSeed() == original);
    CHECK(rig.processor->seedHistory().at(0) == fresh);
    CHECK(improvNotesFor(*rig.processor) == before);
}
