#pragma once

#include <cstdint>

#include "Plugin/Sound/AdditiveVoice.h"
#include "Plugin/Sound/DrumVoice.h"
#include "Plugin/Sound/FmVoice.h"
#include "Plugin/Sound/InstrumentId.h"
#include "Plugin/Sound/KarplusVoice.h"
#include "Plugin/Sound/ModalVoice.h"
#include "Plugin/Sound/SubtractiveVoice.h"

namespace arpe
{
struct MixGains
{
    float left = 1.0f;
    float right = 1.0f;
    float reverb = 0.0f;
    float delay = 0.0f;
};

struct MixTargets
{
    float* left;
    float* right;
    float* reverb;
    float* delay;
};

class SynthVoice
{
public:
    void start(InstrumentId instrument, int note, float velocity, double sampleRate, float brightness,
               std::uint32_t seed) noexcept;
    void release() noexcept;
    void stop() noexcept { sounding = false; }
    bool active() const noexcept;
    bool releasing() const noexcept;
    float next() noexcept;
    float render(const MixGains& gains, const MixTargets& targets, int start, int end) noexcept;

private:
    enum class Engine : std::uint8_t
    {
        Fm,
        Additive,
        Subtractive,
        Modal,
        Karplus,
        Drum
    };

    static Engine engineOf(InstrumentId instrument) noexcept;

    Engine engine = Engine::Subtractive;
    bool sounding = false;
    FmVoice fm;
    AdditiveVoice additive;
    SubtractiveVoice subtractive;
    ModalVoice modal;
    KarplusVoice karplus;
    DrumVoice drum;
};
}
