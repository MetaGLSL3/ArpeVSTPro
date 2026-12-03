#include "Plugin/ParameterCache.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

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
constexpr int kRoutingCount = 3;
constexpr int kOutputPartCount = 4;
}

ParameterCache::ParameterCache(const juce::AudioProcessorValueTreeState& state)
    : play(rawValue(state, ParameterIds::play)), hostSync(rawValue(state, ParameterIds::hostSync)),
      bpm(rawValue(state, ParameterIds::bpm)), chordSource(rawValue(state, ParameterIds::chordSource)),
      liveQuantize(rawValue(state, ParameterIds::liveQuantize)), voiceCount(rawValue(state, ParameterIds::voiceCount)),
      lowNote(rawValue(state, ParameterIds::lowNote)), highNote(rawValue(state, ParameterIds::highNote)),
      leadingMode(rawValue(state, ParameterIds::leadingMode)),
      temperature(rawValue(state, ParameterIds::temperature)), pathSpan(rawValue(state, ParameterIds::pathSpan)),
      pathRate(rawValue(state, ParameterIds::pathRate)), voicesOn(rawValue(state, ParameterIds::voicesOn)),
      arpOn(rawValue(state, ParameterIds::arpOn)), arpMode(rawValue(state, ParameterIds::arpMode)),
      arpRate(rawValue(state, ParameterIds::arpRate)), arpOctaves(rawValue(state, ParameterIds::arpOctaves)),
      arpGate(rawValue(state, ParameterIds::arpGate)), arpRatchet(rawValue(state, ParameterIds::arpRatchet)),
      arpVelocity(rawValue(state, ParameterIds::arpVelocity)), swing(rawValue(state, ParameterIds::swing)),
      improvOn(rawValue(state, ParameterIds::improvOn)), improvRate(rawValue(state, ParameterIds::improvRate)),
      density(rawValue(state, ParameterIds::density)), tension(rawValue(state, ParameterIds::tension)),
      chromatic(rawValue(state, ParameterIds::chromatic)), approach(rawValue(state, ParameterIds::approach)),
      phraseBars(rawValue(state, ParameterIds::phraseBars)), rest(rawValue(state, ParameterIds::rest)),
      improvLow(rawValue(state, ParameterIds::improvLow)), improvHigh(rawValue(state, ParameterIds::improvHigh)),
      seed(rawValue(state, ParameterIds::seed)), seedLock(rawValue(state, ParameterIds::seedLock)),
      routing(rawValue(state, ParameterIds::routing)), outputPart(rawValue(state, ParameterIds::outputPart)),
      synthOn(rawValue(state, ParameterIds::synthOn)), synthTone(rawValue(state, ParameterIds::synthTone)),
      volume(rawValue(state, ParameterIds::volume))
{
    for (int voice = 0; voice < kMaxVoices; ++voice)
        voiceStyles[static_cast<std::size_t>(voice)] = rawValue(state, ParameterIds::voiceStyle(voice));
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

    settings.voicesOn = readBool(voicesOn);
    settings.arpOn = readBool(arpOn);
    settings.arp.mode = enumOf<ArpMode>(readInt(arpMode), kArpModeCount);
    settings.arp.rate = enumOf<GridRate>(readInt(arpRate), kGridRateCount);
    settings.arp.octaves = readInt(arpOctaves);
    settings.arp.gate = gate;
    settings.arp.ratchet = readInt(arpRatchet);
    settings.arp.velocity = enumOf<VelocityPattern>(readInt(arpVelocity), kVelocityPatternCount);
    settings.arp.swing = swingAmount;
    settings.arp.seed = seedValue;

    const int melodyLow = std::clamp(readInt(improvLow), 0, kHighestMidiNote);
    settings.improvOn = readBool(improvOn);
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
    settings.outputPart = enumOf<OutputPart>(readInt(outputPart), kOutputPartCount);
    settings.synthOn = readBool(synthOn);
    settings.synthTone = readFraction(synthTone);
    settings.outputGain = std::pow(kDecade, read(volume) / kDecibelsPerGainDecade);

    return settings;
}
}
