#include "Plugin/Sound/SynthVoice.h"

#include <algorithm>
#include <cmath>

namespace arpe
{
namespace
{
template <typename Voice>
float renderVoice(Voice& voice, const MixGains& gains, const MixTargets& targets, int start, int end) noexcept
{
    float peak = 0.0f;
    for (int index = start; index < end && voice.active(); ++index)
    {
        const float value = voice.next();
        targets.left[index] += value * gains.left;
        targets.right[index] += value * gains.right;
        targets.reverb[index] += value * gains.reverb;
        targets.delay[index] += value * gains.delay;
        peak = std::max(peak, std::abs(value));
    }
    return peak * std::max(gains.left, gains.right);
}
}

SynthVoice::Engine SynthVoice::engineOf(InstrumentId instrument) noexcept
{
    switch (instrument)
    {
    case InstrumentId::ElectricPiano:
    case InstrumentId::GlassBells:
        return Engine::Fm;
    case InstrumentId::FeltKeys:
    case InstrumentId::DrawbarOrgan:
        return Engine::Additive;
    case InstrumentId::Marimba:
    case InstrumentId::Vibraphone:
        return Engine::Modal;
    case InstrumentId::NylonPluck:
    case InstrumentId::UprightBass:
        return Engine::Karplus;
    case InstrumentId::DrumKit:
        return Engine::Drum;
    default:
        break;
    }
    return Engine::Subtractive;
}

void SynthVoice::start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
                       std::uint32_t seed) noexcept
{
    engine = engineOf(instrument);
    sounding = true;
    switch (engine)
    {
    case Engine::Fm:
        fm.start(instrument, note, velocity, sampleRate, brightness);
        break;
    case Engine::Additive:
        additive.start(instrument, note, velocity, sampleRate, brightness, seed);
        break;
    case Engine::Subtractive:
        subtractive.start(instrument, note, velocity, sampleRate, brightness, seed);
        break;
    case Engine::Modal:
        modal.start(instrument, note, velocity, sampleRate, brightness);
        break;
    case Engine::Karplus:
        karplus.start(instrument, note, velocity, sampleRate, brightness, seed);
        break;
    case Engine::Drum:
        drum.start(note, velocity, sampleRate, brightness, seed);
        break;
    }
}

void SynthVoice::release() noexcept
{
    switch (engine)
    {
    case Engine::Fm:
        fm.release();
        break;
    case Engine::Additive:
        additive.release();
        break;
    case Engine::Subtractive:
        subtractive.release();
        break;
    case Engine::Modal:
        modal.release();
        break;
    case Engine::Karplus:
        karplus.release();
        break;
    case Engine::Drum:
        drum.release();
        break;
    }
}

bool SynthVoice::active() const noexcept
{
    if (!sounding)
        return false;
    switch (engine)
    {
    case Engine::Fm:
        return fm.active();
    case Engine::Additive:
        return additive.active();
    case Engine::Subtractive:
        return subtractive.active();
    case Engine::Modal:
        return modal.active();
    case Engine::Karplus:
        return karplus.active();
    case Engine::Drum:
        break;
    }
    return drum.active();
}

bool SynthVoice::releasing() const noexcept
{
    switch (engine)
    {
    case Engine::Fm:
        return fm.releasing();
    case Engine::Additive:
        return additive.releasing();
    case Engine::Subtractive:
        return subtractive.releasing();
    case Engine::Modal:
        return modal.releasing();
    case Engine::Karplus:
        return karplus.releasing();
    case Engine::Drum:
        break;
    }
    return drum.releasing();
}

float SynthVoice::next() noexcept
{
    switch (engine)
    {
    case Engine::Fm:
        return fm.next();
    case Engine::Additive:
        return additive.next();
    case Engine::Subtractive:
        return subtractive.next();
    case Engine::Modal:
        return modal.next();
    case Engine::Karplus:
        return karplus.next();
    case Engine::Drum:
        break;
    }
    return drum.next();
}

float SynthVoice::render(const MixGains& gains, const MixTargets& targets, int start, int end) noexcept
{
    if (!sounding)
        return 0.0f;
    switch (engine)
    {
    case Engine::Fm:
        return renderVoice(fm, gains, targets, start, end);
    case Engine::Additive:
        return renderVoice(additive, gains, targets, start, end);
    case Engine::Subtractive:
        return renderVoice(subtractive, gains, targets, start, end);
    case Engine::Modal:
        return renderVoice(modal, gains, targets, start, end);
    case Engine::Karplus:
        return renderVoice(karplus, gains, targets, start, end);
    case Engine::Drum:
        break;
    }
    return renderVoice(drum, gains, targets, start, end);
}
}
