#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "Core/Parts/PartId.h"

namespace arpe
{
enum class InstrumentId : std::uint8_t
{
    ElectricPiano,
    FeltKeys,
    DrawbarOrgan,
    WarmPad,
    StringEnsemble,
    BrassSection,
    GlassBells,
    Marimba,
    Vibraphone,
    NylonPluck,
    MellowLead,
    SawLead,
    BreathFlute,
    UprightBass,
    SynthBass,
    SubBass,
    DrumKit,
    ClassicPreview
};

inline constexpr int kInstrumentCount = 18;

inline constexpr std::array<std::string_view, kInstrumentCount> kInstrumentNames{
    "Electric Piano", "Felt Keys",  "Drawbar Organ", "Warm Pad",     "String Ensemble", "Brass Section",
    "Glass Bells",    "Marimba",    "Vibraphone",    "Nylon Pluck",  "Mellow Lead",     "Saw Lead",
    "Breath Flute",   "Upright Bass", "Synth Bass",  "Sub Bass",     "Drum Kit",        "Classic Preview"};

inline constexpr std::array<InstrumentId, kPartCount> kDefaultInstruments{
    InstrumentId::StringEnsemble, InstrumentId::ElectricPiano, InstrumentId::MellowLead,
    InstrumentId::UprightBass,    InstrumentId::FeltKeys,      InstrumentId::DrumKit};
}
