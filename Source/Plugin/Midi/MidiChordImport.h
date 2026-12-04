#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "Core/Theory/Chord.h"

namespace arpe
{
class MidiChordImport
{
public:
    static constexpr int kDrumChannel = 10;

    static Progression detect(const juce::MidiFile& file);
    static Progression detect(const juce::File& file);
};
}
