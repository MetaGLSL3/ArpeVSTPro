#include "Plugin/Inspire.h"

#include <random>

#include "Plugin/Parameters.h"

namespace arpe
{
namespace
{
constexpr int kDrumKit = 16;
constexpr int kFirstBassInstrument = 13;
constexpr int kLastBassInstrument = 15;
constexpr int kLastMelodicInstrument = 12;

std::vector<int> range(int first, int last)
{
    std::vector<int> values;
    for (int value = first; value <= last; ++value)
        values.push_back(value);
    return values;
}

InspireRule number(const char* id, InspireSection section, float low, float high)
{
    return {id, section, low, high, {}};
}

InspireRule choice(const juce::String& id, InspireSection section, std::vector<int> choices)
{
    return {id, section, 0.0f, 0.0f, std::move(choices)};
}

std::vector<InspireRule> buildRules()
{
    namespace Ids = ParameterIds;
    using S = InspireSection;
    std::vector<InspireRule> rules{
        choice(Ids::voiceCount, S::Harmony, range(3, 6)),
        choice(Ids::leadingMode, S::Harmony, range(0, 2)),
        number(Ids::temperature, S::Harmony, 0.5f, 2.0f),
        number(Ids::pathSpan, S::Harmony, 0.125f, 0.5f),
        choice(Ids::pathRate, S::Harmony, {2, 4, 5}),
        choice(Ids::arpMode, S::Arp, range(0, 9)),
        choice(Ids::arpRate, S::Arp, {2, 4, 5, 7}),
        choice(Ids::arpOctaves, S::Arp, range(1, 3)),
        number(Ids::arpGate, S::Arp, 35.0f, 90.0f),
        choice(Ids::arpRatchet, S::Arp, range(1, 2)),
        choice(Ids::arpVelocity, S::Arp, range(0, 5)),
        number(Ids::swing, S::Arp, 0.0f, 62.0f),
        choice(Ids::improvRate, S::Improv, {2, 4, 5}),
        number(Ids::density, S::Improv, 25.0f, 75.0f),
        number(Ids::tension, S::Improv, 20.0f, 80.0f),
        number(Ids::chromatic, S::Improv, 0.0f, 50.0f),
        choice(Ids::phraseBars, S::Improv, range(1, 4)),
        number(Ids::rest, S::Improv, 10.0f, 50.0f),
        number(Ids::improvSyncopation, S::Improv, 10.0f, 70.0f),
        number(Ids::improvRhythmVariety, S::Improv, 20.0f, 80.0f),
        number(Ids::improvCreativity, S::Improv, 20.0f, 80.0f),
        number(Ids::improvLeaps, S::Improv, 10.0f, 60.0f),
        number(Ids::improvMotif, S::Improv, 20.0f, 80.0f),
        choice(Ids::improvStyle, S::Improv, range(0, 11)),
        choice(Ids::improvArticulation, S::Improv, range(0, 2)),
        number(Ids::improvIntensity, S::Improv, 30.0f, 80.0f),
        choice(Ids::bassStyle, S::Band, range(0, 7)),
        choice(Ids::compVoicing, S::Band, range(0, 6)),
        choice(Ids::compPattern, S::Band, range(0, 8)),
        number(Ids::compDensity, S::Band, 25.0f, 75.0f),
        choice(Ids::drumGroove, S::Band, range(0, 12)),
        choice(Ids::drumFillBars, S::Band, range(0, 2)),
        number(Ids::drumComplexity, S::Band, 20.0f, 80.0f),
        number(Ids::synthTone, S::Sound, 30.0f, 80.0f),
        number(Ids::reverbSize, S::Sound, 20.0f, 80.0f),
        number(Ids::reverbLevel, S::Sound, 10.0f, 45.0f),
        choice(Ids::delayTime, S::Sound, range(0, 2)),
        number(Ids::delayFeedback, S::Sound, 10.0f, 50.0f),
    };
    for (const auto part : {PartId::Voices, PartId::Arp, PartId::Improv, PartId::Comp})
        rules.push_back(choice(Ids::part(part, PartField::Instrument), S::Sound, range(0, kLastMelodicInstrument)));
    rules.push_back(choice(Ids::part(PartId::Bass, PartField::Instrument), S::Sound,
                           range(kFirstBassInstrument, kLastBassInstrument)));
    rules.push_back(choice(Ids::part(PartId::Drums, PartField::Instrument), S::Sound, {kDrumKit}));
    return rules;
}
}

juce::String Inspire::nameOf(InspireSection section)
{
    switch (section)
    {
    case InspireSection::Harmony:
        return "Harmony";
    case InspireSection::Arp:
        return "Arp";
    case InspireSection::Improv:
        return "Improv";
    case InspireSection::Band:
        return "Band";
    case InspireSection::Sound:
        break;
    }
    return "Sound";
}

const std::vector<InspireRule>& Inspire::rules()
{
    static const std::vector<InspireRule> table = buildRules();
    return table;
}

void Inspire::apply(juce::AudioProcessorValueTreeState& state, const InspireLocks& locks, std::uint32_t seed)
{
    std::mt19937 random{seed};
    for (const auto& rule : rules())
    {
        if (locks[static_cast<std::size_t>(rule.section)])
            continue;
        auto* parameter = state.getParameter(rule.parameterId);
        if (parameter == nullptr)
            continue;

        float value = rule.low;
        if (rule.choices.empty())
        {
            value = std::uniform_real_distribution<float>{rule.low, rule.high}(random);
        }
        else
        {
            std::uniform_int_distribution<std::size_t> pick{0, rule.choices.size() - 1};
            value = static_cast<float>(rule.choices[pick(random)]);
        }
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    }
}
}
