#pragma once

#include <algorithm>
#include <array>

#include "Core/Parts/PartId.h"

namespace arpe
{
inline constexpr int kFirstPartChannel = 1;
inline constexpr int kNoProgramChange = -1;
inline constexpr int kDefaultPartVolume = 100;
inline constexpr int kLowestMidiNote = 0;
inline constexpr int kHighestMidiNoteNumber = 127;
inline constexpr int kLowestMidiVelocity = 1;
inline constexpr int kHighestMidiVelocity = 127;
inline constexpr float kRoundingOffset = 0.5f;

struct PartSettings
{
    bool enabled = false;
    bool mute = false;
    bool solo = false;
    int channel = kFirstPartChannel;
    int transpose = 0;
    float velocityScale = 1.0f;
    int program = kNoProgramChange;
    int bankMsb = 0;
    int bankLsb = 0;
    int volume = kDefaultPartVolume;
    int pan = 0;
    int instrument = 0;
    float levelDb = 0.0f;
    float panInternal = 0.0f;
    float reverb = 0.0f;
    float delay = 0.0f;

    friend bool operator==(const PartSettings&, const PartSettings&) = default;
};

using PartSettingsSet = std::array<PartSettings, kPartCount>;

struct PartRoute
{
    bool audible = false;
    int channel = kFirstPartChannel;
    int transpose = 0;

    friend bool operator==(const PartRoute&, const PartRoute&) = default;
};

using PartRouteSet = std::array<PartRoute, kPartCount>;

constexpr bool anySolo(const PartSettingsSet& parts) noexcept
{
    return std::any_of(parts.begin(), parts.end(), [](const PartSettings& part) { return part.solo; });
}

constexpr bool isAudible(const PartSettingsSet& parts, PartId part) noexcept
{
    const PartSettings& settings = parts[indexOf(part)];
    return settings.enabled && !settings.mute && (settings.solo || !anySolo(parts));
}

constexpr PartRouteSet routesOf(const PartSettingsSet& parts) noexcept
{
    PartRouteSet routes{};
    for (std::size_t index = 0; index < routes.size(); ++index)
        routes[index] = {isAudible(parts, static_cast<PartId>(index)), parts[index].channel, parts[index].transpose};
    return routes;
}

constexpr int transposedNote(const PartSettings& part, int note) noexcept
{
    return std::clamp(note + part.transpose, kLowestMidiNote, kHighestMidiNoteNumber);
}

constexpr int scaledVelocity(const PartSettings& part, int velocity) noexcept
{
    return std::clamp(static_cast<int>(static_cast<float>(velocity) * part.velocityScale + kRoundingOffset),
                      kLowestMidiVelocity, kHighestMidiVelocity);
}
}
