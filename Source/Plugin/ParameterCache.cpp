#include "Plugin/ParameterCache.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "Core/Improv/IntensityArc.h"
#include "Plugin/Midi/GeneralMidi.h"
#include "Core/Improv/PhraseStyle.h"
#include "Core/Random.h"

namespace arpe
{
namespace
{
constexpr float kPercentScale = 0.01f;
constexpr float kDecibelsPerGainDecade = 20.0f;
constexpr float kDecade = 10.0f;
constexpr float kBoolThreshold = 0.5f;
constexpr int kHighestMidiNote = 127;

std::atomic<float>* rawValue(const juce::AudioProcessorValueTreeState& state, const juce::String& identifier)
{
    auto* value = state.getRawParameterValue(identifier);
    jassert(value != nullptr);
    return value;
}

template <typename Enum>
Enum enumOf(int index, int count) noexcept
{
    return static_cast<Enum>(std::clamp(index, 0, count - 1));
}

constexpr int kChordSourceCount = 2;
constexpr int kLiveQuantizeCount = 4;
constexpr int kLeadingModeCount = 3;
constexpr int kRoutingCount = 4;
constexpr int kOutputPartCount = 4;
constexpr int kMidiChannels = 16;
constexpr std::array<int, 3> kTradeBarChoices{2, 4, 8};

int programOf(PartId part, int index) noexcept
{
    if (index <= 0)
        return kNoProgramChange;
    if (part == PartId::Drums)
    {
        const auto& kits = GeneralMidi::drumKitPrograms();
        return kits[static_cast<std::size_t>(std::min(index, static_cast<int>(kits.size())) - 1)];
    }
    return std::min(index, GeneralMidi::kProgramCount) - 1;
}

int fillBarsAt(int index) noexcept
{
    constexpr std::array<int, 3> kFillBars{4, 8, 16};
    return kFillBars[static_cast<std::size_t>(std::clamp(index, 0, static_cast<int>(kFillBars.size()) - 1))];
}

constexpr std::array<int, 5> kIntroOutroBars{0, 2, 4, 8, 16};
constexpr std::array<int, 6> kMainSectionBars{4, 8, 12, 16, 24, 32};
constexpr std::array<int, 3> kPreChorusBars{2, 4, 8};
constexpr std::array<int, 3> kShortSectionBars{4, 8, 16};
constexpr std::array<int, 4> kSoloBars{4, 8, 16, 32};
constexpr int kRootChoiceOffset = 9;

template <std::size_t Count>
int barsAt(const std::array<int, Count>& choices, int index) noexcept
{
    return choices[static_cast<std::size_t>(std::clamp(index, 0, static_cast<int>(Count) - 1))];
}

std::uint8_t rootOfChoice(int index) noexcept
{
    return static_cast<std::uint8_t>((std::clamp(index, 0, kPitchClasses - 1) + kRootChoiceOffset) % kPitchClasses);
}

int tradeBarsAt(int index) noexcept
{
    return kTradeBarChoices[static_cast<std::size_t>(std::clamp(index, 0, static_cast<int>(kTradeBarChoices.size()) - 1))];
}

void muteOutsideOutputPart(PartSettingsSet& parts, OutputPart output) noexcept
{
    if (output == OutputPart::All)
        return;

    constexpr std::array<PartId, 3> kSelectable{PartId::Voices, PartId::Arp, PartId::Improv};
    const PartId audible = kSelectable[static_cast<std::size_t>(output) - 1];
    for (std::size_t part = 0; part < parts.size(); ++part)
        if (part != indexOf(audible))
            parts[part].mute = true;
}
}

ParameterCache::ParameterCache(const juce::AudioProcessorValueTreeState& state)
    : play(rawValue(state, ParameterIds::play)), hostSync(rawValue(state, ParameterIds::hostSync)),
      bpm(rawValue(state, ParameterIds::bpm)), voicesOn(rawValue(state, ParameterIds::voicesOn)),
      arpOn(rawValue(state, ParameterIds::arpOn)), improvOn(rawValue(state, ParameterIds::improvOn)),
      chordSource(rawValue(state, ParameterIds::chordSource)),
      liveQuantize(rawValue(state, ParameterIds::liveQuantize)), voiceCount(rawValue(state, ParameterIds::voiceCount)),
      lowNote(rawValue(state, ParameterIds::lowNote)), highNote(rawValue(state, ParameterIds::highNote)),
      leadingMode(rawValue(state, ParameterIds::leadingMode)),
      temperature(rawValue(state, ParameterIds::temperature)), pathSpan(rawValue(state, ParameterIds::pathSpan)),
      pathRate(rawValue(state, ParameterIds::pathRate)), arpMode(rawValue(state, ParameterIds::arpMode)),
      arpRate(rawValue(state, ParameterIds::arpRate)), arpOctaves(rawValue(state, ParameterIds::arpOctaves)),
      arpGate(rawValue(state, ParameterIds::arpGate)), arpRatchet(rawValue(state, ParameterIds::arpRatchet)),
      arpVelocity(rawValue(state, ParameterIds::arpVelocity)), swing(rawValue(state, ParameterIds::swing)),
      improvRate(rawValue(state, ParameterIds::improvRate)),
      density(rawValue(state, ParameterIds::density)), tension(rawValue(state, ParameterIds::tension)),
      chromatic(rawValue(state, ParameterIds::chromatic)), approach(rawValue(state, ParameterIds::approach)),
      phraseBars(rawValue(state, ParameterIds::phraseBars)), rest(rawValue(state, ParameterIds::rest)),
      improvLow(rawValue(state, ParameterIds::improvLow)), improvHigh(rawValue(state, ParameterIds::improvHigh)),
      seed(rawValue(state, ParameterIds::seed)), seedLock(rawValue(state, ParameterIds::seedLock)),
      routing(rawValue(state, ParameterIds::routing)), outputPart(rawValue(state, ParameterIds::outputPart)),
      synthOn(rawValue(state, ParameterIds::synthOn)), synthTone(rawValue(state, ParameterIds::synthTone)),
      volume(rawValue(state, ParameterIds::volume)), meter(rawValue(state, ParameterIds::meter)),
      improvSyncopation(rawValue(state, ParameterIds::improvSyncopation)),
      improvRhythmVariety(rawValue(state, ParameterIds::improvRhythmVariety)),
      improvCreativity(rawValue(state, ParameterIds::improvCreativity)),
      improvLeaps(rawValue(state, ParameterIds::improvLeaps)), improvMotif(rawValue(state, ParameterIds::improvMotif)),
      improvStyle(rawValue(state, ParameterIds::improvStyle)), improvSafety(rawValue(state, ParameterIds::improvSafety)),
      improvArticulation(rawValue(state, ParameterIds::improvArticulation)),
      improvFeel(rawValue(state, ParameterIds::improvFeel)),
      improvHumanize(rawValue(state, ParameterIds::improvHumanize)),
      improvExpression(rawValue(state, ParameterIds::improvExpression)),
      pitchBendRange(rawValue(state, ParameterIds::pitchBendRange)),
      improvIntensity(rawValue(state, ParameterIds::improvIntensity)),
      improvBuild(rawValue(state, ParameterIds::improvBuild)),
      improvBuildBars(rawValue(state, ParameterIds::improvBuildBars)),
      improvInteraction(rawValue(state, ParameterIds::improvInteraction)),
      tradeBars(rawValue(state, ParameterIds::tradeBars)),
      harmonyInterval(rawValue(state, ParameterIds::harmonyInterval)),
      leadInputChannel(rawValue(state, ParameterIds::leadInputChannel)),
      splitNote(rawValue(state, ParameterIds::splitNote)),
      bassStyle(rawValue(state, ParameterIds::bassStyle)), bassLow(rawValue(state, ParameterIds::bassLow)),
      bassHigh(rawValue(state, ParameterIds::bassHigh)), compVoicing(rawValue(state, ParameterIds::compVoicing)),
      compPattern(rawValue(state, ParameterIds::compPattern)), compLow(rawValue(state, ParameterIds::compLow)),
      compHigh(rawValue(state, ParameterIds::compHigh)), compDensity(rawValue(state, ParameterIds::compDensity)),
      drumGroove(rawValue(state, ParameterIds::drumGroove)), drumFillBars(rawValue(state, ParameterIds::drumFillBars)),
      drumComplexity(rawValue(state, ParameterIds::drumComplexity)),
      drumVariation(rawValue(state, ParameterIds::drumVariation)),
      drumFeel(rawValue(state, ParameterIds::drumFeel)), drumHumanize(rawValue(state, ParameterIds::drumHumanize)),
      drumSongAware(rawValue(state, ParameterIds::drumSongAware)),
      drumLockBass(rawValue(state, ParameterIds::drumLockBass)), drumGhost(rawValue(state, ParameterIds::drumGhost)),
      drumHiHatOpen(rawValue(state, ParameterIds::drumHiHatOpen)),
      drumFillStyle(rawValue(state, ParameterIds::drumFillStyle)),
      reverbSize(rawValue(state, ParameterIds::reverbSize)), reverbLevel(rawValue(state, ParameterIds::reverbLevel)),
      delayTime(rawValue(state, ParameterIds::delayTime)), delayFeedback(rawValue(state, ParameterIds::delayFeedback)),
      songOn(rawValue(state, ParameterIds::songOn)),
      songSource(rawValue(state, ParameterIds::songSource)),
      songStyle(rawValue(state, ParameterIds::songStyle)),
      songRoot(rawValue(state, ParameterIds::songRoot)),
      songMode(rawValue(state, ParameterIds::songMode)),
      songForm(rawValue(state, ParameterIds::songForm)),
      songLengthUnit(rawValue(state, ParameterIds::songLengthUnit)),
      songSeconds(rawValue(state, ParameterIds::songSeconds)),
      songBarsTarget(rawValue(state, ParameterIds::songBarsTarget)),
      songFit(rawValue(state, ParameterIds::songFit)),
      songIntroBars(rawValue(state, ParameterIds::songIntroBars)),
      songVerses(rawValue(state, ParameterIds::songVerses)),
      songVerseBars(rawValue(state, ParameterIds::songVerseBars)),
      songPreChorus(rawValue(state, ParameterIds::songPreChorus)),
      songPreChorusBars(rawValue(state, ParameterIds::songPreChorusBars)),
      songChoruses(rawValue(state, ParameterIds::songChoruses)),
      songChorusBars(rawValue(state, ParameterIds::songChorusBars)),
      songBridges(rawValue(state, ParameterIds::songBridges)),
      songBridgeBars(rawValue(state, ParameterIds::songBridgeBars)),
      songSolos(rawValue(state, ParameterIds::songSolos)),
      songSoloBars(rawValue(state, ParameterIds::songSoloBars)),
      songBreakdown(rawValue(state, ParameterIds::songBreakdown)),
      songBreakdownBars(rawValue(state, ParameterIds::songBreakdownBars)),
      songOutroBars(rawValue(state, ParameterIds::songOutroBars)),
      songEnd(rawValue(state, ParameterIds::songEnd)),
      songSeed(rawValue(state, ParameterIds::songSeed)),
      songSeedLock(rawValue(state, ParameterIds::songSeedLock))
{
    for (int voice = 0; voice < kMaxVoices; ++voice)
        voiceStyles[static_cast<std::size_t>(voice)] = rawValue(state, ParameterIds::voiceStyle(voice));

    for (int part = 0; part < kPartCount; ++part)
        for (int field = 0; field < kPartFieldCount; ++field)
            partValues[static_cast<std::size_t>(part)][static_cast<std::size_t>(field)] =
                rawValue(state, ParameterIds::part(static_cast<PartId>(part), static_cast<PartField>(field)));
}

PartSettingsSet ParameterCache::readParts() const noexcept
{
    PartSettingsSet parts{};
    for (std::size_t part = 0; part < parts.size(); ++part)
    {
        const auto value = [&](PartField field) { return partValues[part][static_cast<std::size_t>(field)]; };
        const auto midiData = [&](PartField field) { return std::clamp(readInt(value(field)), 0, kHighestMidiNote); };
        PartSettings& settings = parts[part];
        settings.enabled = readBool(value(PartField::Enabled));
        settings.mute = readBool(value(PartField::Mute));
        settings.solo = readBool(value(PartField::Solo));
        settings.channel = std::clamp(readInt(value(PartField::Channel)), kFirstPartChannel, kMidiChannels);
        settings.transpose = readInt(value(PartField::Transpose));
        settings.velocityScale = readFraction(value(PartField::Velocity));
        settings.program = programOf(static_cast<PartId>(part), readInt(value(PartField::Program)));
        settings.bankMsb = midiData(PartField::BankMsb);
        settings.bankLsb = midiData(PartField::BankLsb);
        settings.volume = midiData(PartField::Volume);
        settings.pan = readInt(value(PartField::Pan));
        settings.instrument = readInt(value(PartField::Instrument));
        settings.levelDb = read(value(PartField::Level));
        settings.panInternal = readFraction(value(PartField::PanInternal));
        settings.reverb = readFraction(value(PartField::Reverb));
        settings.delay = readFraction(value(PartField::Delay));
    }
    return parts;
}

float ParameterCache::read(Value value) const noexcept
{
    return value->load(std::memory_order_relaxed);
}

bool ParameterCache::readBool(Value value) const noexcept
{
    return read(value) >= kBoolThreshold;
}

int ParameterCache::readInt(Value value) const noexcept
{
    return static_cast<int>(std::lround(read(value)));
}

float ParameterCache::readFraction(Value value) const noexcept
{
    return read(value) * kPercentScale;
}

SongSettings ParameterCache::readSong() const noexcept
{
    SongSettings song;
    song.on = readBool(songOn);
    song.source = enumOf<SongSource>(readInt(songSource), kSongSourceCount);
    song.style = enumOf<ImprovStyle>(readInt(songStyle), kImprovStyleCount);
    song.key = SongKey{rootOfChoice(readInt(songRoot)), enumOf<SongMode>(readInt(songMode), kSongModeCount)};
    song.form = enumOf<SongForm>(readInt(songForm), kSongFormCount);
    song.lengthUnit = enumOf<SongLengthUnit>(readInt(songLengthUnit), kSongLengthUnitCount);
    song.seconds = std::clamp(readInt(songSeconds), SongSettings::kMinimumSeconds, SongSettings::kMaximumSeconds);
    song.barsTarget =
        std::clamp(readInt(songBarsTarget), SongSettings::kMinimumBarsTarget, SongSettings::kMaximumBarsTarget);
    song.fit = readBool(songFit);
    song.introBars = barsAt(kIntroOutroBars, readInt(songIntroBars));
    song.verses = std::clamp(readInt(songVerses), 0, SongSettings::kMaximumVerses);
    song.verseBars = barsAt(kMainSectionBars, readInt(songVerseBars));
    song.preChorus = readBool(songPreChorus);
    song.preChorusBars = barsAt(kPreChorusBars, readInt(songPreChorusBars));
    song.choruses = std::clamp(readInt(songChoruses), 0, SongSettings::kMaximumChoruses);
    song.chorusBars = barsAt(kMainSectionBars, readInt(songChorusBars));
    song.bridges = std::clamp(readInt(songBridges), 0, SongSettings::kMaximumBridges);
    song.bridgeBars = barsAt(kShortSectionBars, readInt(songBridgeBars));
    song.solos = std::clamp(readInt(songSolos), 0, SongSettings::kMaximumSolos);
    song.soloBars = barsAt(kSoloBars, readInt(songSoloBars));
    song.breakdown = readBool(songBreakdown);
    song.breakdownBars = barsAt(kShortSectionBars, readInt(songBreakdownBars));
    song.outroBars = barsAt(kIntroOutroBars, readInt(songOutroBars));
    song.end = enumOf<SongEnd>(readInt(songEnd), kSongEndCount);
    const double seedValue = std::clamp(static_cast<double>(read(songSeed)), 0.0,
                                        static_cast<double>(SongSettings::kMaximumSeed));
    song.seed = static_cast<std::uint32_t>(std::llround(seedValue));
    song.seedLock = readBool(songSeedLock);
    return song;
}

EngineSettings ParameterCache::build() const noexcept
{
    EngineSettings settings;
    const auto seedValue = static_cast<std::uint64_t>(std::max(0, readInt(seed)));
    const double swingAmount = static_cast<double>(readFraction(swing));
    const float gate = readFraction(arpGate);

    settings.play = readBool(play);
    settings.hostSync = readBool(hostSync);
    settings.bpm = static_cast<double>(read(bpm));
    settings.chordSource = enumOf<ChordSource>(readInt(chordSource), kChordSourceCount);
    settings.liveQuantize = enumOf<LiveQuantize>(readInt(liveQuantize), kLiveQuantizeCount);

    const int voiceLow = std::clamp(readInt(lowNote), 0, kHighestMidiNote);
    settings.voicing.voiceCount = std::clamp(readInt(voiceCount), kMinVoices, kMaxVoices);
    settings.voicing.low = voiceLow;
    settings.voicing.high = std::clamp(std::max(readInt(highNote), voiceLow + kMinimumRangeWidth), 0, kHighestMidiNote);
    settings.voicing.mode = enumOf<LeadingMode>(readInt(leadingMode), kLeadingModeCount);
    settings.voicing.temperature = read(temperature);
    settings.voicing.seed = seedValue;

    settings.paths.span = read(pathSpan);
    settings.paths.step = static_cast<float>(beatsPerStep(enumOf<GridRate>(readInt(pathRate), kGridRateCount)));
    for (std::size_t voice = 0; voice < voiceStyles.size(); ++voice)
        settings.paths.styles[voice] = enumOf<PathStyle>(readInt(voiceStyles[voice]), kPathStyleCount);

    settings.arp.mode = enumOf<ArpMode>(readInt(arpMode), kArpModeCount);
    settings.arp.rate = enumOf<GridRate>(readInt(arpRate), kGridRateCount);
    settings.arp.octaves = readInt(arpOctaves);
    settings.arp.gate = gate;
    settings.arp.ratchet = readInt(arpRatchet);
    settings.arp.velocity = enumOf<VelocityPattern>(readInt(arpVelocity), kVelocityPatternCount);
    settings.arp.swing = swingAmount;
    settings.arp.seed = seedValue;

    const int melodyLow = std::clamp(readInt(improvLow), 0, kHighestMidiNote);
    settings.improv.rate = enumOf<GridRate>(readInt(improvRate), kGridRateCount);
    settings.improv.swing = swingAmount;
    settings.improv.density = readFraction(density);
    settings.improv.tension = readFraction(tension);
    settings.improv.chromatic = readFraction(chromatic);
    settings.improv.approach = readBool(approach);
    settings.improv.phraseBars = readInt(phraseBars);
    settings.improv.rest = readFraction(rest);
    settings.improv.low = melodyLow;
    settings.improv.high =
        std::clamp(std::max(readInt(improvHigh), melodyLow + kMinimumRangeWidth), 0, kHighestMidiNote);
    settings.improv.seed = seedValue;
    settings.improv.seedLock = readBool(seedLock);
    settings.improv.gate = gate;

    settings.routing = enumOf<MidiRouting>(readInt(routing), kRoutingCount);
    settings.parts = readParts();
    settings.parts[indexOf(PartId::Voices)].enabled = readBool(voicesOn);
    settings.parts[indexOf(PartId::Arp)].enabled = readBool(arpOn);
    settings.parts[indexOf(PartId::Improv)].enabled = readBool(improvOn);
    muteOutsideOutputPart(settings.parts, enumOf<OutputPart>(readInt(outputPart), kOutputPartCount));
    settings.meter = Meter{enumOf<MeterKind>(readInt(meter), kMeterCount)};
    settings.improv.meter = settings.meter;
    settings.improv.syncopation = readFraction(improvSyncopation);
    settings.improv.rhythmVariety = readFraction(improvRhythmVariety);
    settings.improv.creativity = readFraction(improvCreativity);
    settings.improv.leaps = readFraction(improvLeaps);
    settings.improv.motif = readFraction(improvMotif);
    settings.improv.style = enumOf<ImprovStyle>(readInt(improvStyle), kImprovStyleCount);
    settings.improv.safety = enumOf<ImprovSafety>(readInt(improvSafety), kImprovSafetyCount);
    settings.improv.articulation = enumOf<ArticulationMode>(readInt(improvArticulation), kArticulationModeCount);
    settings.improv.feelMilliseconds = read(improvFeel);
    settings.improv.humanize = readFraction(improvHumanize);
    settings.improv.expression = readBool(improvExpression);
    settings.improv.bendRange = std::clamp(readInt(pitchBendRange), 1, 12);
    settings.improv.intensity = readFraction(improvIntensity);
    settings.improv.build = readBool(improvBuild);
    settings.improv.buildBars = std::clamp(readInt(improvBuildBars), IntensityArc::kMinimumBuildBars,
                                           IntensityArc::kMaximumBuildBars);
    settings.improv.interaction = enumOf<InteractionMode>(readInt(improvInteraction), kInteractionModeCount);
    settings.improv.tradeBars = tradeBarsAt(readInt(tradeBars));
    settings.improv.harmony = enumOf<HarmonyInterval>(readInt(harmonyInterval), kHarmonyIntervalCount);
    settings.improv.leadChannel = std::clamp(readInt(leadInputChannel), kAnyLeadChannel, kMidiChannels);
    settings.improv.splitNote = std::clamp(readInt(splitNote), 0, kHighestMidiNote);
    settings.improv = resolveStyleDefaults(settings.improv, styleProfile(settings.improv.style));
    settings.bass.style = enumOf<BassStyle>(readInt(bassStyle), kBassStyleCount);
    settings.bass.followed = settings.improv.style;
    settings.bass.low = readInt(bassLow);
    settings.bass.high = readInt(bassHigh);
    BassEngine::normalizeRange(settings.bass.low, settings.bass.high);
    settings.bass.meter = settings.meter;
    settings.bass.seed = seedValue;
    settings.comp.voicing = enumOf<CompVoicing>(readInt(compVoicing), kCompVoicingCount);
    settings.comp.pattern = enumOf<CompPattern>(readInt(compPattern), kCompPatternCount);
    settings.comp.followed = settings.improv.style;
    settings.comp.low = readInt(compLow);
    settings.comp.high = readInt(compHigh);
    CompEngine::normalizeRange(settings.comp.low, settings.comp.high);
    settings.comp.density = readFraction(compDensity);
    settings.comp.meter = settings.meter;
    settings.comp.seed = seedValue;
    settings.drums.groove = enumOf<DrumGroove>(readInt(drumGroove), kDrumGrooveCount);
    settings.drums.followed = settings.improv.style;
    settings.drums.fillBars = fillBarsAt(readInt(drumFillBars));
    settings.drums.complexity = readFraction(drumComplexity);
    settings.drums.variation = readFraction(drumVariation);
    settings.drums.feelMs = read(drumFeel);
    settings.drums.humanize = readFraction(drumHumanize);
    settings.drums.songAware = readBool(drumSongAware);
    settings.drums.lockBass = readFraction(drumLockBass);
    settings.drums.ghost = readFraction(drumGhost);
    settings.drums.openHat = readFraction(drumHiHatOpen);
    settings.drums.fillStyle = enumOf<FillStyle>(readInt(drumFillStyle), kFillStyleCount);
    settings.drums.swing = swingAmount;
    settings.drums.bpm = settings.bpm;
    settings.drums.meter = settings.meter;
    settings.drums.seed = seedValue;
    if (settings.parts[indexOf(PartId::Bass)].enabled)
        settings.voicing.low =
            std::max(settings.voicing.low, std::min(settings.bass.high + 1, settings.voicing.high - kMinimumRangeWidth));
    settings.sound.enabled = readBool(synthOn);
    settings.sound.brightness = readFraction(synthTone);
    settings.sound.masterGain = std::pow(kDecade, read(volume) / kDecibelsPerGainDecade);
    settings.sound.reverbSize = readFraction(reverbSize);
    settings.sound.reverbLevel = readFraction(reverbLevel);
    settings.sound.delayTime = enumOf<DelayTime>(readInt(delayTime), kDelayTimeCount);
    settings.sound.delayFeedback = readFraction(delayFeedback);
    settings.song = readSong();
    if (settings.song.on)
    {
        settings.voicing.seed =
            Random::mix(settings.song.seed, indexOf(PartId::Voices), 0x564f4943u);
        settings.arp.seed = Random::mix(settings.song.seed, indexOf(PartId::Arp), 0x41525031u);
        settings.improv.seed = Random::mix(settings.song.seed, indexOf(PartId::Improv), 0x494d5052u);
        settings.bass.seed = Random::mix(settings.song.seed, indexOf(PartId::Bass), 0x42415353u);
        settings.comp.seed = Random::mix(settings.song.seed, indexOf(PartId::Comp), 0x434f4d50u);
        settings.drums.seed = Random::mix(settings.song.seed, indexOf(PartId::Drums), 0x4452554du);
    }

    return settings;
}
}
