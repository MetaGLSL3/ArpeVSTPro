# ArpeVST Pro

ArpeVST Pro is a VST3 instrument and standalone application for Windows. It receives the current chord and the next
chord, moves each voice of the chord along its own path to a note of the next chord, plays an arpeggio over the moving
voices and improvises a melody from the chord scales and tensions. Everything is drawn in motion in real time with
OpenGL.

## Free of charge

ArpeVST Pro is free of charge. It has no activation, trial, payment or licence key.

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

## License

ArpeVST Pro is distributed under the ArpeVST Pro Free Source-Available License. You may use it free of charge,
including to make music for any purpose, and share it free of charge under the same license. Selling it, including it
in a paid product or removing the attribution to Patrick JAILLET - MetaGLSL is not allowed. See `LICENSE` for the full
terms and `NOTICE` for third-party components.

## JUCE licensing

ArpeVST Pro is built with JUCE, which CMake fetches during configuration. Anyone who modifies, builds or distributes
ArpeVST Pro must hold the JUCE licence that applies to them. See https://juce.com/legal/juce-9-licence/.

Copyright (c) 2026 Patrick JAILLET - MetaGLSL
