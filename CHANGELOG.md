# Changelog

## 2.2.0

### Improviser

- Phrases are planned with targets, cadences and motifs, with twelve distinct style behaviours.
- Interaction and band awareness keep the solo clear of your playing and of the sounding parts.
- Song transitions no longer move the last solo note to a pitch that is wrong over the current chord.
- Dense chord charts are planned about three times faster.

### Presets

- Every factory preset now uses Strict safety. Your own presets and sessions are unchanged.

### Quality

- A reproducible quality harness checks every style over the progression corpus and every factory preset.

## 2.1.2

### Mixer

- Replaced the wide mixer table with six colour-coded vertical channel strips, vertical level faders and segmented
  meters. All existing controls are retained, with scrolling available when the editor is too small to show them all.

### Content

- Added 30 stylistically distinct factory presets, bringing the library to 116 presets.

## 2.1.1

### Mixer

- The horizontal scrollbar now sits directly below the mixer rows, making the remaining columns easier to find and reach.

## 2.1.0

### Song Mode

- Complete songs with intro, verses, pre-choruses, choruses, bridges, solos, breakdowns and outro.
- Song tab with base note, mode, source, form, duration, section counts and lengths, seed actions, end behaviour,
  drum controls and a section matrix.
- Section-aware bass, comping, arpeggios, voices and improvisation.
- Whole-song MIDI export with section markers and key signatures.

### Quality

- Strict and Resolved Chromatic improvisation safety levels with final note guarding.
- Deterministic song plans, corpus-based quality tests and no-wrong-note checks.

### Content

- 24 new factory Song presets, two for each of the 12 improviser styles.

## 2.0.0

ArpeVST Pro becomes a six-part band, released as `ArpeVSTPro-2.0.0-Setup.exe`. Presets and sessions saved with
version 1 load unchanged, with the version 1 preview sound on every part.

### Band

- Three new parts: bass in eight styles, comping in eight patterns and seven voicings, and drums in twelve grooves with
  fills and a complexity control. Each has a Follow Style setting that matches the improviser style.
- Eight meters, from 2/4 to 12/8, for the band, the canvas and the exported MIDI files.

### Improvisation

- A new improvisation engine: phrase planning in question and answer, chord-change targets, motif development and
  harmonic analysis of the progression.
- Twelve styles, and intensity, creativity, motif, syncopation, rhythm variety, leaps, articulation, feel and humanize
  controls.
- Pitch bends and vibrato, and a solo build over 8 to 128 bars.
- Five interaction modes with the notes you play: Off, Listen, Call & Response, Trade and Harmony, with a lead channel
  and a split note.
- The improviser is off by default and is turned on in the Improv tab.

### Mixer and sound

- A Mixer tab with on, mute, solo, channel, General MIDI program, transpose, velocity, MIDI volume and MIDI pan for
  each part, and a new Custom MIDI routing that uses the channel of each part.
- A multi-timbral engine with 18 synthesised instruments, a shared reverb and a tempo-synced delay, with level, pan,
  sends and a meter for each part.
- Six extra stereo outputs in the VST3 plug-in, one per part.
- In the standalone application, a MIDI output device per part and a hosted VST3 instrument per part, with its state
  saved and restored.

### Harmony

- Sections, forms, repeats, keys, Roman numerals and scale overrides in the progression text.
- Form editor, transpose buttons, Roman numeral display, a palette of diatonic chords and import of chords from a MIDI
  file.
- Up to 256 chords after expansion, and 18 factory progressions.

### Workflow

- 62 factory presets in nine categories, installed read-only in the shared program data folder, with a browser,
  search, tags, favourites and previous and next buttons.
- Undo and redo, A/B compare, MIDI learn on every control and Inspire.
- Multitrack MIDI file export, MIDI drag and drop into the DAW and capture of the last 64 bars played.

### Interface

- Part colours and a legend with the instrument of each part.
- The planned solo phrase with its target notes, the bass, comping and drum lanes, and your lead notes linked to the
  answers on the canvas.
- A new program and installer icon.

### Quality

- The note stream of every block is checked so that a note-off always follows its note-on, even when several parts
  share a channel.
- Validated with pluginval at strictness level 10 and the Steinberg VST3 validator, with the extra outputs.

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
