#pragma once

#include <array>
#include <cstdint>

#include "Core/Constants.h"
#include "Core/FixedVector.h"
#include "Core/Parts/PartSettings.h"

namespace arpe
{
enum class ControlKind : std::uint8_t
{
    PitchBend,
    Controller,
    ProgramChange
};

struct MidiControlMessage
{
    int sampleOffset;
    std::uint8_t channel;
    ControlKind kind;
    std::uint8_t number;
    int value;
    PartId part = PartId::Voices;
};

inline constexpr int kMaxControlMessages = 512;
using MidiControlMessages = FixedVector<MidiControlMessage, kMaxControlMessages>;

struct PartProgram
{
    bool active = false;
    FixedVector<int, kMaxVoices> channels;
    int program = kNoProgramChange;
    int bankMsb = 0;
    int bankLsb = 0;
    int volume = kDefaultPartVolume;
    int pan = 0;

    bool sameAs(const PartProgram& other) const noexcept;
};

using PartPrograms = std::array<PartProgram, kPartCount>;

class ProgramChangeSender
{
public:
    static constexpr std::uint8_t kBankSelectMsb = 0;
    static constexpr std::uint8_t kBankSelectLsb = 32;
    static constexpr std::uint8_t kChannelVolume = 7;
    static constexpr std::uint8_t kPanController = 10;
    static constexpr int kPanCentre = 64;

    void requestResend() noexcept { resend = true; }
    void send(const PartPrograms& programs, MidiControlMessages& output) noexcept;

private:
    static void emit(PartId part, const PartProgram& program, MidiControlMessages& output) noexcept;

    PartPrograms sent{};
    bool resend = true;
};
}
