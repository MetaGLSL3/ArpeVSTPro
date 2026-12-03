# ArpeVST Pro

ArpeVST Pro is a VST3 instrument and standalone application for Windows. It receives the current chord and the next
chord, moves each voice of the chord along its own path to a note of the next chord, plays an arpeggio over the moving
voices and improvises a melody from the chord scales and tensions. Everything is drawn in motion in real time with
OpenGL.

## Free of charge

ArpeVST Pro is free of charge. It has no activation, trial, payment or licence key.

## Install

Download `ArpeVSTPro-1.0.0-Setup.exe` from the GitHub release and run it. The installer puts the VST3 plug-in in
`C:\Program Files\Common Files\VST3` and the standalone application in `C:\Program Files\MetaGLSL\ArpeVST Pro`. Both
components can be chosen in a custom installation. The user manual is `docs/UserManual.md`.

### Windows SmartScreen

The installer is not code-signed, so Windows SmartScreen may show "Windows protected your PC". Click **More info**,
check that the file is `ArpeVSTPro-1.0.0-Setup.exe`, then click **Run anyway**.

### Verify the download

The release notes give the SHA-256 checksum of the installer. Compare it with the checksum of the downloaded file in
PowerShell:

```
Get-FileHash .\ArpeVSTPro-1.0.0-Setup.exe -Algorithm SHA256
```

Both values must be identical. If they differ, delete the file and download it again from the GitHub release.

## Requirements

- Windows 10 version 1607 or later, x64
- Visual Studio 2022 or later with the C++ desktop workload and the Windows SDK
- CMake 3.22 or later
- Git for Windows
- Python 3 with Pillow

## Build

```
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The VST3 plug-in and the standalone application are written to `build/release/ArpeVSTPro_artefacts/Release`.

## Quality checks

```
cmake --preset asan
cmake --build --preset asan --target ArpeTests
ctest --preset asan
python Scripts/validate_plugin.py --vst3-sdk <path to vst3sdk>
python Scripts/check_comments.py
```

The `asan` preset runs the tests in Debug with AddressSanitizer, without the allocation, benchmark and soak tests,
whose results depend on optimised code. `validate_plugin.py` builds the Steinberg `validator` from the VST3 SDK
sources, downloads pluginval 1.0.4 and runs both on the release VST3 at strictness level 10. Routing steps for each
host are in `docs/DawSetup.md`.

## Standalone application

The standalone application plays through the internal clock with the preview synth on. Click **Options** to choose
the audio device, the MIDI inputs and the MIDI output. Audio runs through Windows Audio (WASAPI) or DirectSound; ASIO
is not included. The audio and MIDI settings and the last plug-in state are saved on quit and restored on the next
launch. Every sounding note is released when the audio or MIDI device changes and when the application quits.

### Sending the standalone MIDI into a DAW

Windows has no built-in virtual MIDI cable. To record or play the standalone MIDI output in a DAW, install a virtual
MIDI port such as loopMIDI, create a port, select it as the MIDI output in **Options**, then enable the same port as a
MIDI input in the DAW.

### MIDI channels

| MIDI Routing | Voices | Arpeggio | Improvisation |
|--------------|--------|----------|---------------|
| By Part | 3 | 1 | 2 |
| By Voice | voice N on channel N | 9 | 10 |
| Single Channel | 1 | 1 | 1 |

## License

ArpeVST Pro is distributed under the ArpeVST Pro Free Source-Available License. You may use it free of charge,
including to make music for any purpose, and share it free of charge under the same license. Selling it, including it
in a paid product or removing the attribution to Patrick JAILLET - MetaGLSL is not allowed. See `LICENSE` for the full
terms and `NOTICE` for third-party components.

## JUCE licensing

ArpeVST Pro is built with JUCE, which CMake fetches during configuration. Anyone who modifies, builds or distributes
ArpeVST Pro must hold the JUCE licence that applies to them. See https://juce.com/legal/juce-9-licence/.

Copyright (c) 2026 Patrick JAILLET - MetaGLSL
