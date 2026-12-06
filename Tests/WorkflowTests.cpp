#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>
#include <memory>
#include <random>
#include <vector>

#include "AllocationGuard.h"
#include "Plugin/Inspire.h"
#include "Plugin/Midi/MidiLearn.h"
#include "Plugin/Parameters.h"
#include "Plugin/PluginProcessor.h"
#include "Plugin/StateSerializer.h"
#include "Ui/HeaderBar.h"
#include "Ui/PluginEditor.h"
#include "Ui/WorkflowPanels.h"

namespace
{
namespace Ids = arpe::ParameterIds;

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;
constexpr float kTolerance = 1.0e-4f;
constexpr int kLearnChannel = 2;
constexpr int kLearnController = 74;

struct Snapshot
{
    std::vector<float> values;
    juce::String progression;
};

Snapshot snapshotOf(arpe::PluginProcessor& processor)
{
    Snapshot snapshot;
    for (auto* parameter : processor.getParameters())
        snapshot.values.push_back(parameter->getValue());
    snapshot.progression = processor.progressionText();
    return snapshot;
}

bool same(const Snapshot& a, const Snapshot& b)
{
    if (a.progression != b.progression || a.values.size() != b.values.size())
    {
        UNSCOPED_INFO("progression " << a.progression << " vs " << b.progression);
        return false;
    }
    for (std::size_t index = 0; index < a.values.size(); ++index)
        if (std::abs(a.values[index] - b.values[index]) > kTolerance)
        {
            UNSCOPED_INFO("parameter " << index << " " << a.values[index] << " vs " << b.values[index]);
            return false;
        }
    return true;
}

float valueOf(arpe::PluginProcessor& processor, const juce::String& id)
{
    auto* parameter = processor.parameters().getParameter(id);
    REQUIRE(parameter != nullptr);
    return parameter->convertFrom0to1(parameter->getValue());
}

void setValue(arpe::PluginProcessor& processor, const juce::String& id, float value)
{
    auto* parameter = processor.parameters().getParameter(id);
    REQUIRE(parameter != nullptr);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void sendController(arpe::PluginProcessor& processor, int channel, int controller, int value)
{
    juce::AudioBuffer<float> audio(2, kBlock);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::controllerEvent(channel, controller, value), 0);
    processor.processBlock(audio, midi);
}

juce::File emptyFolder(const juce::String& name)
{
    auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name);
    folder.deleteRecursively();
    folder.createDirectory();
    return folder;
}

std::unique_ptr<arpe::PluginProcessor> processorWithPresets(const juce::File& user)
{
    auto processor = std::make_unique<arpe::PluginProcessor>();
    processor->setPresetFolders(juce::File(ARPE_PRESET_DIR), user);
    return processor;
}

int countWithCategory(const arpe::PresetLibrary& library, const juce::String& category)
{
    int count = 0;
    for (const auto& preset : library.presets())
        count += preset.metadata.category == category ? 1 : 0;
    return count;
}
}

TEST_CASE("undo and redo of 100 random edits return to every intermediate state", "[workflow][undo]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto processor = std::make_unique<arpe::PluginProcessor>();
    processor->prepareToPlay(kRate, kBlock);
    const auto& parameters = processor->getParameters();
    const std::vector<juce::String> progressions{"Dm7 G7 Cmaj7", "Am F C G", "[A] Cm7 F7 x2 [B] Bbmaj7 ; A B A",
                                                 "key=Eb ii7 V7 Imaj7", "Cmaj7(lydian):8 Fmaj7"};
    std::mt19937 random{2026};
    constexpr int kEdits = 100;
    constexpr int kProgressionEveryNth = 4;

    std::vector<Snapshot> states{snapshotOf(*processor)};
    for (int edit = 0; edit < kEdits; ++edit)
    {
        processor->beginEdit();
        if (edit % kProgressionEveryNth == 0)
        {
            const auto& text = progressions[static_cast<std::size_t>(edit / kProgressionEveryNth) % progressions.size()];
            REQUIRE(processor->setProgressionText(text));
        }
        else
        {
            while (true)
            {
                auto* parameter = parameters[static_cast<int>(random() % static_cast<unsigned>(parameters.size()))];
                const float before = parameter->getValue();
                auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
                REQUIRE(ranged != nullptr);
                const float target = std::uniform_real_distribution<float>{0.0f, 1.0f}(random);
                ranged->setValueNotifyingHost(ranged->convertTo0to1(ranged->convertFrom0to1(target)));
                if (std::abs(parameter->getValue() - before) > kTolerance)
                    break;
            }
        }
        states.push_back(snapshotOf(*processor));
    }
    processor->beginEdit();

    for (int step = kEdits - 1; step >= 0; --step)
    {
        INFO("undo to state " << step);
        REQUIRE(processor->undo());
        CHECK(same(snapshotOf(*processor), states[static_cast<std::size_t>(step)]));
    }
    CHECK_FALSE(processor->canUndo());
    for (int step = 1; step <= kEdits; ++step)
    {
        INFO("redo to state " << step);
        REQUIRE(processor->redo());
        CHECK(same(snapshotOf(*processor), states[static_cast<std::size_t>(step)]));
    }
    CHECK_FALSE(processor->canRedo());
}

TEST_CASE("A/B compare keeps two full states, switches and copies A to B", "[workflow][compare]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto processor = std::make_unique<arpe::PluginProcessor>();
    using Slot = arpe::PluginProcessor::CompareSlot;
    setValue(*processor, Ids::bpm, 100.0f);
    REQUIRE(processor->setProgressionText("Am F C G"));
    CHECK(processor->compareSlot() == Slot::A);

    processor->switchCompare();
    CHECK(processor->compareSlot() == Slot::B);
    CHECK(valueOf(*processor, Ids::bpm) == 100.0f);
    setValue(*processor, Ids::bpm, 150.0f);
    REQUIRE(processor->setProgressionText("Dm7 G7"));

    processor->switchCompare();
    CHECK(processor->compareSlot() == Slot::A);
    CHECK(valueOf(*processor, Ids::bpm) == 100.0f);
    CHECK(processor->progressionText() == "Am F C G");

    processor->switchCompare();
    CHECK(valueOf(*processor, Ids::bpm) == 150.0f);
    CHECK(processor->progressionText() == "Dm7 G7");

    processor->copyAToB();
    CHECK(processor->compareSlot() == Slot::B);
    CHECK(valueOf(*processor, Ids::bpm) == 100.0f);
    CHECK(processor->progressionText() == "Am F C G");

    processor->switchCompare();
    setValue(*processor, Ids::bpm, 90.0f);
    processor->copyAToB();
    processor->switchCompare();
    CHECK(valueOf(*processor, Ids::bpm) == 90.0f);
}

TEST_CASE("MIDI learn maps, applies and restores controller mappings", "[workflow][midilearn]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto processor = std::make_unique<arpe::PluginProcessor>();
    processor->prepareToPlay(kRate, kBlock);
    auto& learn = processor->midiLearn();

    learn.learn(Ids::density);
    CHECK(learn.learningParameter() == Ids::density);
    sendController(*processor, kLearnChannel, kLearnController, 10);
    learn.dispatchPending();
    const auto mapping = learn.mappingOf(Ids::density);
    REQUIRE(mapping.has_value());
    CHECK(mapping->channel == kLearnChannel);
    CHECK(mapping->controller == kLearnController);
    CHECK(learn.learningParameter().isEmpty());

    sendController(*processor, kLearnChannel, kLearnController, arpe::MidiLearn::kHighestControllerValue);
    learn.dispatchPending();
    CHECK(valueOf(*processor, Ids::density) == 100.0f);
    sendController(*processor, kLearnChannel + 1, kLearnController, 0);
    learn.dispatchPending();
    CHECK(valueOf(*processor, Ids::density) == 100.0f);

    learn.learn(Ids::tension);
    sendController(*processor, kLearnChannel, kLearnController, 0);
    learn.dispatchPending();
    CHECK_FALSE(learn.mappingOf(Ids::density).has_value());
    REQUIRE(learn.mappingOf(Ids::tension).has_value());

    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    auto restored = std::make_unique<arpe::PluginProcessor>();
    restored->prepareToPlay(kRate, kBlock);
    restored->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    REQUIRE(restored->midiLearn().mappingOf(Ids::tension).has_value());
    sendController(*restored, kLearnChannel, kLearnController, arpe::MidiLearn::kHighestControllerValue);
    restored->midiLearn().dispatchPending();
    CHECK(valueOf(*restored, Ids::tension) == 100.0f);

    REQUIRE(restored->loadPreset(juce::File(ARPE_PRESET_DIR).getChildFile("Pop Anthem.arpepreset")));
    CHECK(restored->midiLearn().mappingOf(Ids::tension).has_value());

    const auto menu = arpe::MidiLearnMenu::menuFor(restored->midiLearn(), Ids::tension);
    std::vector<juce::String> items;
    for (juce::PopupMenu::MenuItemIterator iterator(menu); iterator.next();)
        items.push_back(iterator.getItem().text);
    REQUIRE(items.size() == 2);
    CHECK(items[0].startsWith("MIDI Learn"));
    CHECK(items[1] == "Forget");
    arpe::MidiLearnMenu::handle(restored->midiLearn(), Ids::tension, arpe::MidiLearnMenu::forgetItem);
    CHECK_FALSE(restored->midiLearn().mappingOf(Ids::tension).has_value());

    std::unique_ptr<juce::AudioProcessorEditor> editor{restored->createEditor()};
    auto* main = dynamic_cast<arpe::PluginEditor*>(editor.get());
    REQUIRE(main != nullptr);
    auto* control = main->headerBar().findChildWithID(Ids::bpm);
    REQUIRE(control != nullptr);
    REQUIRE(control->getNumChildComponents() > 0);
    const juce::Component* inner = control->getChildComponent(0);
    CHECK(arpe::MidiLearnMenu::targetOf(inner, restored->parameters()) == Ids::bpm);
    CHECK(arpe::MidiLearnMenu::targetOf(&main->headerBar(), restored->parameters()).isEmpty());
}

TEST_CASE("the audio side of MIDI learn never allocates", "[workflow][midilearn][realtime]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto processor = std::make_unique<arpe::PluginProcessor>();
    processor->prepareToPlay(kRate, kBlock);
    setValue(*processor, Ids::play, 1.0f);
    processor->midiLearn().learn(Ids::density);
    sendController(*processor, kLearnChannel, kLearnController, 0);
    processor->midiLearn().dispatchPending();

    juce::AudioBuffer<float> audio(2, kBlock);
    juce::MidiBuffer midi;
    midi.ensureSize(arpe::PluginProcessor::kMidiReservationBytes);
    constexpr int kBlocks = 2000;
    constexpr int kControllersPerBlock = 4;
    std::size_t allocations = 0;
    arpe::testing::AllocationGuard::resetCount();
    for (int block = 0; block < kBlocks; ++block)
    {
        midi.clear();
        for (int index = 0; index < kControllersPerBlock; ++index)
            midi.addEvent(juce::MidiMessage::controllerEvent(kLearnChannel, kLearnController, (block + index) % 128),
                          index);
        {
            const arpe::testing::AllocationGuard guard;
            processor->processBlock(audio, midi);
            allocations += arpe::testing::AllocationGuard::allocations();
            arpe::testing::AllocationGuard::resetCount();
        }
        if (block % 16 == 0)
            processor->midiLearn().dispatchPending();
    }
    CHECK(allocations == 0);
}

TEST_CASE("the preset browser filters the factory set by search, category, tag and favourites", "[workflow][presets]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto user = emptyFolder("ArpeVSTProBrowserTest");
    auto processor = processorWithPresets(user);
    const auto library = processor->presetLibrary();
    REQUIRE(library.presets().size() >= 116);
    for (const auto& preset : library.presets())
    {
        INFO(preset.name);
        CHECK(preset.factory);
        CHECK(arpe::PresetLibrary::categories().contains(preset.metadata.category));
        CHECK(preset.metadata.tags.size() > 0);
        CHECK(preset.metadata.author.isNotEmpty());
        CHECK(preset.metadata.description.isNotEmpty());
    }

    arpe::PresetBrowser browser{*processor};
    CHECK(browser.resultCount() == static_cast<int>(library.presets().size()));
    REQUIRE(browser.categoryButtonCount() == 1 + arpe::PresetLibrary::categories().size());

    browser.setCategory("Jazz");
    CHECK(browser.resultCount() == countWithCategory(library, "Jazz"));
    for (int row = 0; row < browser.resultCount(); ++row)
        CHECK(browser.result(row).metadata.category == "Jazz");

    browser.setSearch("THREE TONIC CYCLES");
    REQUIRE(browser.resultCount() == 1);
    CHECK(browser.result(0).name == "Three Tonic Cycles");
    browser.setCategory("Blues");
    CHECK(browser.resultCount() == 0);

    browser.setCategory({});
    browser.setSearch("GOSPEL PASSING CHORDS");
    REQUIRE(browser.resultCount() == 1);
    CHECK(browser.result(0).name == "Gospel Turnaround");

    browser.setSearch({});
    browser.setTag("live input");
    CHECK(browser.resultCount() == countWithCategory(library, "Live"));
    browser.setTag({});

    browser.setSource(arpe::PresetSource::User);
    CHECK(browser.resultCount() == 0);
    browser.setSource(arpe::PresetSource::All);

    browser.toggleFavourite(0);
    const auto favourite = browser.result(0).name;
    browser.setFavouritesOnly(true);
    REQUIRE(browser.resultCount() == 1);
    CHECK(browser.result(0).name == favourite);
    CHECK(processor->favouritePresets().contains(favourite));
    CHECK(browser.loadResult(0));
    CHECK(processor->currentPresetFile().getFileNameWithoutExtension() == favourite);
    CHECK(processor->favouritePresets().contains(favourite));
    CHECK(processor->presetMetadata().category.isNotEmpty());

    REQUIRE(processor->loadNeighbourPreset(1));
    CHECK(processor->currentPresetFile() == library.presets()[1].file);
    REQUIRE(processor->loadNeighbourPreset(-1));
    REQUIRE(processor->loadNeighbourPreset(-1));
    CHECK(processor->currentPresetFile() == library.presets().back().file);

    REQUIRE(processor->savePreset(user.getChildFile("Mine.arpepreset")));
    arpe::PresetBrowser withUser{*processor};
    withUser.setSource(arpe::PresetSource::User);
    REQUIRE(withUser.resultCount() == 1);
    CHECK(withUser.result(0).metadata.category == processor->presetMetadata().category);
    user.deleteRecursively();
}

TEST_CASE("Inspire never produces an invalid state, respects locks and is undoable", "[workflow][inspire]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto processor = std::make_unique<arpe::PluginProcessor>();
    processor->setInspireLock(arpe::InspireSection::Harmony, true);
    processor->setInspireLock(arpe::InspireSection::Band, true);
    const auto& rules = arpe::Inspire::rules();
    constexpr int kRounds = 60;

    for (std::uint32_t seed = 1; seed <= kRounds; ++seed)
    {
        std::map<juce::String, float> before;
        for (const auto& rule : rules)
            before[rule.parameterId] = valueOf(*processor, rule.parameterId);
        const auto beforeState = snapshotOf(*processor);

        processor->inspire(seed);

        for (const auto& rule : rules)
        {
            INFO(rule.parameterId << " seed " << seed);
            const float value = valueOf(*processor, rule.parameterId);
            const auto section = rule.section;
            if (section == arpe::InspireSection::Harmony || section == arpe::InspireSection::Band)
            {
                CHECK(value == before[rule.parameterId]);
                continue;
            }
            if (rule.choices.empty())
            {
                CHECK(value >= rule.low - kTolerance);
                CHECK(value <= rule.high + kTolerance);
            }
            else
            {
                CHECK(std::find(rule.choices.begin(), rule.choices.end(), static_cast<int>(std::lround(value))) !=
                      rule.choices.end());
            }
        }
        CHECK(valueOf(*processor, Ids::lowNote) < valueOf(*processor, Ids::highNote));

        juce::MemoryBlock state;
        processor->getStateInformation(state);
        CHECK(arpe::StateSerializer::readBinary(state.getData(), static_cast<int>(state.getSize()),
                                                processor->parameters().state.getType())
                  .has_value());

        if (seed % 10 == 0)
        {
            REQUIRE(processor->undo());
            CHECK(same(snapshotOf(*processor), beforeState));
            REQUIRE(processor->redo());
        }
    }

    auto unlocked = std::make_unique<arpe::PluginProcessor>();
    const auto initial = snapshotOf(*unlocked);
    unlocked->inspire(7);
    CHECK_FALSE(same(snapshotOf(*unlocked), initial));
}

TEST_CASE("the header offers undo, redo, compare, preset navigation, browser and Inspire", "[workflow][ui]")
{
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    auto processor = std::make_unique<arpe::PluginProcessor>();
    std::unique_ptr<juce::AudioProcessorEditor> editor{processor->createEditor()};
    auto* main = dynamic_cast<arpe::PluginEditor*>(editor.get());
    REQUIRE(main != nullptr);
    auto& header = main->headerBar();
    for (const char* id :
         {"undo", "redo", "compare", "copyCompare", "previousPreset", "nextPreset", "browsePresets", "inspire"})
    {
        INFO(id);
        auto* button = dynamic_cast<juce::Button*>(header.findChildWithID(id));
        REQUIRE(button != nullptr);
        CHECK(header.getLocalBounds().contains(button->getBounds()));
    }

    auto* undo = dynamic_cast<juce::Button*>(header.findChildWithID("undo"));
    header.refreshWorkflow();
    CHECK_FALSE(undo->isEnabled());
    REQUIRE(processor->setProgressionText("Am F C G"));
    header.refreshWorkflow();
    CHECK(undo->isEnabled());
    CHECK(main->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)));
    CHECK(processor->progressionText() != "Am F C G");
    CHECK(main->keyPressed(juce::KeyPress('y', juce::ModifierKeys::commandModifier, 0)));
    CHECK(processor->progressionText() == "Am F C G");

    auto* compare = dynamic_cast<juce::Button*>(header.findChildWithID("compare"));
    compare->onClick();
    CHECK(compare->getButtonText() == "B");

    arpe::InspirePanel panel{*processor};
    panel.lockButton(arpe::InspireSection::Sound).setToggleState(true, juce::sendNotificationSync);
    CHECK(processor->inspireLocks()[static_cast<std::size_t>(arpe::InspireSection::Sound)]);
}
