# Changelog

## Unreleased

- 20 factory presets, installed in `Documents/ArpeVST Pro/Presets`.
- The improviser is off by default and is turned on in the Improv tab.

## 1.0.0

First release, as an unsigned Windows installer `ArpeVSTPro-1.0.0-Setup.exe` that installs the VST3 plug-in and the
standalone application.

### Harmony

- Chord progressions typed as text, with 18 chord qualities, slash bass notes and chord lengths in beats.
- Live MIDI chord detection with quantised chord changes.
- Voice leading for 3 to 8 voices in three modes: Proximity, Resolution Rules and Probabilistic.
- An individual path for each voice to its target note at the next chord, in seven styles.

### Performance

- Arpeggiator with 10 modes, 9 rates, 1 to 4 octaves, gate, ratchet, swing and 6 velocity patterns.
- Improviser driven by chord tones, scale, tensions and chromaticism, with phrases, rests, chord-change targeting and
  a lockable seed.
- MIDI output by part, by voice or on a single channel, with a part filter.
- Built-in preview synth.
- Every sounding note is released on stop, jump, routing change, bypass, panic, device change and quit.

### Interface

- Brushed metal editor, resizable from 75 % to 200 %, with full keyboard navigation and tooltips.
- Real-time OpenGL canvas with the harmonic grid, voice trails, planned voice paths, arpeggio arcs, improvisation
  comets and playhead glows, and a fallback view when OpenGL 3.2 is unavailable.
- Presets in `Documents/ArpeVST Pro/Presets`.

### Standalone

- Audio through Windows Audio or DirectSound, with MIDI input and output selection.
- Settings and last state restored at launch.

### Quality

- Automated tests, AddressSanitizer run, pluginval at strictness level 10, Steinberg VST3 validator and a Windows
  continuous integration pipeline.
