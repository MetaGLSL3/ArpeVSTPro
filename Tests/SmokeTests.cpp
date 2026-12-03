#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <thread>
#include <type_traits>

#include "Core/FixedVector.h"
#include "Core/Random.h"
#include "Core/Theory/Note.h"
#include "Core/TripleBuffer.h"
#include "Plugin/PluginProcessor.h"
#include "Ui/MetalLookAndFeel.h"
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
