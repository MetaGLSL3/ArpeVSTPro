#pragma once

#include <array>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Core/Parts/PartSettings.h"
#include "Core/Performance/CaptureFifo.h"
#include "Core/Song/SongTypes.h"

namespace arpe
{
struct ExportPart
{
    bool enabled = false;
    juce::String name;
    int channel = kFirstPartChannel;
    int program = kNoProgramChange;
    int bankMsb = 0;
    int bankLsb = 0;
    int volume = kDefaultPartVolume;
    int pan = 0;
};

struct ExportMarker
{
    double ppq = 0.0;
    juce::String name;
};

struct ExportScore
{
    double bpm = 120.0;
    int numerator = 4;
    int denominator = 4;
    double startPpq = 0.0;
    double endPpq = 0.0;
    std::vector<ExportMarker> markers;
    std::array<ExportPart, kPartCount> parts{};
    std::vector<PlayedNote> notes;
    SongKey key{0, SongMode::Major};
};

class MidiFileExporter
{
public:
    static constexpr int kTicksPerQuarter = 960;
    static constexpr int kMarkerMetaType = 6;
    static constexpr int kTrackNameMetaType = 3;

    static juce::MidiFile build(const ExportScore& score);
    static bool write(const ExportScore& score, const juce::File& file);
    static double ticksOf(double ppq, double startPpq) noexcept;
};
}
