#include "Plugin/Midi/ProgramChangeSender.h"

#include <algorithm>

namespace arpe
{
namespace
{
constexpr int kBlockStart = 0;
constexpr int kHighestData = 127;
}

bool PartProgram::sameAs(const PartProgram& other) const noexcept
{
    if (active != other.active || program != other.program || bankMsb != other.bankMsb || bankLsb != other.bankLsb ||
        volume != other.volume || pan != other.pan || channels.size() != other.channels.size())
        return false;
    return std::equal(channels.begin(), channels.end(), other.channels.begin());
}

void ProgramChangeSender::send(const PartPrograms& programs, MidiControlMessages& output) noexcept
{
    for (std::size_t part = 0; part < programs.size(); ++part)
    {
        const PartProgram& program = programs[part];
        if (!resend && program.sameAs(sent[part]))
            continue;
        if (program.active)
            emit(static_cast<PartId>(part), program, output);
        sent[part] = program;
    }
    resend = false;
}

void ProgramChangeSender::emit(PartId part, const PartProgram& program, MidiControlMessages& output) noexcept
{
    const auto controller = [&](int channel, std::uint8_t number, int value) {
        output.push_back({kBlockStart, static_cast<std::uint8_t>(channel), ControlKind::Controller, number,
                          std::clamp(value, 0, kHighestData), part});
    };
    for (const int channel : program.channels)
    {
        if (program.program != kNoProgramChange)
        {
            controller(channel, kBankSelectMsb, program.bankMsb);
            controller(channel, kBankSelectLsb, program.bankLsb);
            output.push_back({kBlockStart, static_cast<std::uint8_t>(channel), ControlKind::ProgramChange,
                              static_cast<std::uint8_t>(std::clamp(program.program, 0, kHighestData)), 0, part});
        }
        controller(channel, kChannelVolume, program.volume);
        controller(channel, kPanController, program.pan + kPanCentre);
    }
}
}
