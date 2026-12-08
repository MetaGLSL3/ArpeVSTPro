# Improvisation Quality Harness

## Data

| File | Content |
| --- | --- |
| `Tests/Data/improv_corpus.txt` | Original progressions written for this repository |
| `Tests/Data/improv_corpus_metadata.txt` | Key, mode, functions, style contexts, meter, form and cadence bars |
| `Tests/Data/improv_quality_gates.txt` | Documented minimum and maximum of every metric |

Rows of the gate file read `style|metric|min or max|` followed by one value per style, in the order Bebop, Ballad, Blues, Modal, Latin, Funk, Pop, Rock, Ambient, Classical, Cinematic, Lo-Fi. Rows starting with `case|` apply to each single progression and seed. Style rows apply to the totals of a style over the whole corpus.

The strong beat, arrival, cadence and approach checks use their own chord tone lookup in `Tests/QualityHarness.h`. Hand written bad lines verify that the gates reject scale runs, repeated fragments, ignored cadences, key drift, silence, excess density and a single pitch.

## Fast cases

```
ctest --preset release -LE "soak|benchmark"
build\release\Release\ArpeTests.exe "[improv][quality]~[soak]~[benchmark]"
```

Budget: the second command stays under 90 seconds. The corpus gates use 4 seeds per progression and style. The transposition matrix covers 12 tonal centres, major and minor, 8 meters, a narrow and a wide register. The real-time comparison covers every style and progression while rotating block sizes, sample rates and tempos.

## Soak cases

```
ctest --preset release -L soak
```

Budget: under 15 minutes. It repeats the style gates over 32 further seeds and compares every style and progression at 3 sample rates and 3 tempos with rotating block sizes.

## Planning budget

```
ctest --preset release -L benchmark
```

An 8 bar phrase is planned in under 200 microseconds with 128 half beat chords, full density, full motif history and 64 sounding band notes. The check applies to Release builds.

## Memory and plugin checks

```
cmake --preset asan
cmake --build --preset asan --target ArpeTests
ctest --preset asan
python Scripts/check_comments.py
python Scripts/validate_plugin.py --vst3-sdk <path to the VST3 SDK> --skip-gui-tests
```

## Failure reports

A failing case names the style index, progression, key, mode, seed, meter, sample rate, tempo or block size that applies, followed by each metric, its limit and its measured value.

## Corpus dimensions

52 original progressions, 12 styles, 4 fixed seeds per progression in the fast cases and 32 further seeds in the soak cases, 8 meters, 12 tonal centres, major and minor, 18 chord qualities and 10,000 random progressions under Strict safety.

## Controls and presets

```
build\release\Release\ArpeTests.exe "[controls],[improv][presets]"
```

Each Improv control is checked against the feature it is named after: density and intensity change onsets per bar, rest changes silence, syncopation off-beat starts, tension non-chord tones, chromaticism and Target Next Chord approach notes, leaps the mean interval, motif the recurrence, phrase length the phrase count, solo build the register span and rate the onset grid. Rhythm Variety and Creativity have subtle effects and are only checked to change the result. Every factory preset that enables the improviser is audited with its saved progression, style and seed.
