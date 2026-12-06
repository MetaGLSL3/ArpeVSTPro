# ArpeVST Pro

**Voice leading, arpeggios and improvisation you can see.**

ArpeVST Pro is a free VST3 instrument and standalone application for Windows. Give it a chord progression, or play
chords live, and it turns them into a full band of six parts: voices that glide to the next chord, an arpeggio over the
moving voices, an improvised solo, a bass line, comping chords and drums. Every part plays on its own MIDI channel, its
own audio output or one of 18 built-in instruments, and everything is drawn in motion on a real-time OpenGL canvas.

[![Download for Windows](https://img.shields.io/badge/Download-Windows%20x64-ffb347?style=for-the-badge)](https://github.com/MetaGLSL3/ArpeVSTPro/releases/latest)
![VST3](https://img.shields.io/badge/format-VST3%20%7C%20Standalone-5bc8ff?style=for-the-badge)
![Free](https://img.shields.io/badge/price-free-b8f26b?style=for-the-badge)

![ArpeVST Pro main window](docs/images/main_window.png)

## Features

### Harmony

- Type a chord progression as text, with 18 chord qualities, slash bass notes and chord lengths in beats, or pick one
  of the 18 factory progressions.
- Sections, forms and repeats (`[A] Dm7 G7 Cmaj7:8 [B] Em7 A7 ; A A B A`), keys and Roman numerals
  (`key=Bb ii7 V7 Imaj7`) and scale overrides (`G7(altered)`).
- Transpose, show chord names or Roman numerals, insert diatonic chords from a palette, or import the chords of a MIDI
  file.
- Play chords live on a MIDI keyboard, with quantised chord changes.
- Voice leading for 3 to 8 voices in three modes, with an individual path for each voice to its next note in seven
  styles.
- Eight meters, from 2/4 to 12/8.

### Improvisation

- A soloist that plans phrases in question and answer, targets the chord changes and develops its own motifs.
- Twelve styles: Bebop, Ballad, Blues, Modal, Latin, Funk, Pop, Rock, Ambient, Classical, Cinematic and Lo-Fi.
- Intensity, creativity, syncopation, rhythm variety, leaps, articulation, feel and humanize controls, pitch bends and
  vibrato, and a solo build over 8 to 128 bars.
- Five interaction modes with the notes you play: Off, Listen, Call & Response, Trade and Harmony.
- A lockable seed and a history of the last ideas.

### Band

- Bass in eight styles, from walking bass and bossa to tumbao and funk.
- Comping in eight patterns and seven voicings, from shell and rootless voicings to drop 2 and quartal.
- Drums in twelve grooves with fills every 4, 8 or 16 bars and a complexity control.
- A Follow Style setting for each part matches the band to the improviser style.

### Mixer and sound

- A mixer strip for each part, with a vertical level fader and meter, on/mute/solo, MIDI routing, instrument and sends.
- 18 built-in instruments, all synthesised: electric piano, felt keys, organ, pad, strings, brass, bells, marimba,
  vibraphone, nylon pluck, two leads, flute, three basses, a drum kit and the classic preview sound of version 1.
- A shared reverb and a tempo-synced delay, with a send per part, and a level meter per part.
- Six extra stereo outputs in the VST3, one per part, for mixing each part on its own track.
- In the standalone application, a MIDI output device per part, or a hosted VST3 instrument per part.

### Workflow

- 116 factory presets: 92 across nine categories and 24 complete Song arrangements, with search, tags and favourites.
- Undo and redo, A/B compare, MIDI learn on every control and Inspire to randomise chosen sections.
- Export the band as a multitrack MIDI file, drag it into your DAW, or capture the last 64 bars you played.
- Build complete songs in Song Mode: choose the base note and mode, form, section counts and lengths, and end
  behaviour. The timeline and section matrix keep every band part synchronized.
- Every sounding note is released on stop, jump, routing change, mute, bypass, panic, device change and quit: no stuck
  notes.

### Interface

- Real-time canvas with the harmonic grid, voice trails, planned voice paths, arpeggio arcs, the planned solo phrase,
  bass, comping and drum lanes, and your own lead notes linked to the answers.
- Brushed metal editor, resizable from 75 % to 200 %, with full keyboard navigation and tooltips.

## Screenshots

### The band view

Time flows from right to left past the amber playhead. Each voice draws its trail and the dashed path to its target in
the next chord; cyan arcs are the arpeggio, magenta comets the improvised solo and dimmed marks its planned phrase. The
bass line, comping blocks and drum hits run along the bottom.

![Real-time canvas](docs/images/canvas.png)

### The mixer

![Mixer tab](docs/images/mixer.png)

### The improvisation panel

![Improv tab](docs/images/improv_panel.png)

## Download and install

1. Download `ArpeVSTPro-2.1.2-Setup.exe` from the
   [latest release](https://github.com/MetaGLSL3/ArpeVSTPro/releases/latest).
2. Run the installer. It puts the VST3 plug-in in `C:\Program Files\Common Files\VST3` and the standalone
   application in `C:\Program Files\MetaGLSL\ArpeVST Pro`. Both components can be chosen in a custom installation.
3. Rescan your plug-ins in your DAW, or launch **ArpeVST Pro** from the Start menu.

### Windows SmartScreen

The installer is not code-signed, so Windows SmartScreen may show "Windows protected your PC". Click **More info**,
check that the file is `ArpeVSTPro-2.1.2-Setup.exe`, then click **Run anyway**.

### Verify the download

The release notes give the SHA-256 checksum of the installer. Compare it with the checksum of the downloaded file in
PowerShell:

```
Get-FileHash .\ArpeVSTPro-2.1.2-Setup.exe -Algorithm SHA256
```

Both values must be identical. If they differ, delete the file and download it again from the GitHub release.

## System requirements

| | |
|---|---|
| Operating system | Windows 10 version 1607 or later, 64-bit |
| Plug-in host | Any DAW that loads VST3 instruments with MIDI output |
| Graphics | OpenGL 3.2 for the canvas; without it, MIDI and sound still work and the canvas shows a notice |

## Quick start

### In a DAW

1. Insert **ArpeVST Pro** as a VST3 instrument on a track.
2. Turn on **Preview Synth** in the Output tab to hear it on its own, or route its MIDI output to other instruments.
3. Start the host transport: with **Host Sync** on, ArpeVST Pro follows the host tempo and position.

Routing steps for each host are in the [DAW setup guide](docs/DawSetup.md).

### Standalone application

The standalone application plays through its internal clock with the preview synth on: press **Play** or the
**Space** key. Click **Options** to choose the audio device, the MIDI inputs and the MIDI output. Audio runs through
Windows Audio (WASAPI) or DirectSound; ASIO is not included. The audio and MIDI settings and the last plug-in state are
saved on quit and restored on the next launch.

To record or play the standalone MIDI output in a DAW, install a virtual MIDI port such as loopMIDI, create a port,
select it as the MIDI output in **Options**, then enable the same port as a MIDI input in the DAW. Windows has no
built-in virtual MIDI cable.

### MIDI channels

| MIDI Routing | Voices | Arpeggio | Improvisation | Bass | Comping | Drums |
|--------------|--------|----------|---------------|------|---------|-------|
| By Part | 3 | 1 | 2 | 4 | 5 | 10 |
| By Voice | voice N on channel N | 9 | 10 | 4 | 5 | 10 |
| Single Channel | 1 | 1 | 1 | 1 | 1 | 10 |
| Custom | Mixer channel | Mixer channel | Mixer channel | Mixer channel | Mixer channel | Mixer channel |

## Documentation

- [User manual](docs/UserManual.md): every control, the chord syntax and the canvas explained.
- [DAW setup](docs/DawSetup.md): routing the parts to other instruments in each host.
- [Changelog](CHANGELOG.md)

## Free of charge

ArpeVST Pro is free of charge. It has no activation, trial, payment or licence key.

## License

ArpeVST Pro is distributed under the ArpeVST Pro Free Source-Available License. You may use it free of charge,
including to make music for any purpose, and share it free of charge under the same license. Selling it, including it
in a paid product or removing the attribution to Patrick JAILLET - MetaGLSL is not allowed. See [LICENSE](LICENSE)
for the full terms and [NOTICE](NOTICE) for third-party components.

VST is a registered trademark of Steinberg Media Technologies GmbH.

## Building from source

### Requirements

- Windows 10 version 1607 or later, x64
- Visual Studio 2022 or later with the C++ desktop workload and the Windows SDK
- CMake 3.22 or later
- Git for Windows
- Python 3 with Pillow

### Build

```
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The VST3 plug-in and the standalone application are written to `build/release/ArpeVSTPro_artefacts/Release`.

### Quality checks

```
cmake --preset asan
cmake --build --preset asan --target ArpeTests
ctest --preset asan
python Scripts/validate_plugin.py --vst3-sdk <path to vst3sdk>
python Scripts/check_comments.py
```

The `asan` preset runs the tests in Debug with AddressSanitizer, without the allocation, benchmark and soak tests,
whose results depend on optimised code. `validate_plugin.py` builds the Steinberg `validator` from the VST3 SDK
sources, downloads pluginval 1.0.4 and runs both on the release VST3 at strictness level 10.

### Improvisation corpus

After building the Release test runner, generate MIDI files and JSON reports for all 12 styles, 52 progressions
and seeds 1 to 3 with:

```
python Scripts/render_improv_corpus.py --output-dir out/improv_corpus_phase64
```

Each report records its progression metadata, style, seed, exact settings, phrase plans, planned notes, global and
per-phrase/per-chord metrics, sounding and inter-phrase silence ratios, and first-failure context. The renderer writes
`improv_baseline_summary.json` with the complete 1,872-case metric matrix. Its default output directory is separate
from the earlier baseline exports.

### JUCE licensing

ArpeVST Pro is built with JUCE, which CMake fetches during configuration. Anyone who modifies, builds or distributes
ArpeVST Pro must hold the JUCE licence that applies to them. See https://juce.com/legal/juce-9-licence/.

---

Copyright (c) 2026 Patrick JAILLET - MetaGLSL
