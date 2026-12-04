# ArpeVST Pro User Manual

ArpeVST Pro takes a chord progression, or the chords you play live, and turns it into three musical parts:

- **Voices**: every note of the chord moves along its own path towards a note of the next chord.
- **Arpeggio**: an arpeggiator plays over the moving voices.
- **Improvisation**: a melody improvised from the scale and tensions of each chord.

The parts are sent as MIDI and can be heard through the built-in preview synth. The canvas in the middle of the window
draws all of it in real time.

## Window

The window is resizable from 75 % to 200 % of its 1280 × 800 design size and keeps its proportions. The last size is
restored when the editor opens again.

Every control shows a tooltip when the mouse rests on it, has an accessible title and can be reached with the Tab key.

### Knobs

- Drag up or down to change the value.
- Hold **Shift** while dragging for fine adjustment.
- Use the mouse wheel to step the value.
- Double-click to return to the default value.
- The value is shown below the knob.

## Header

| Control | Description |
|---------|-------------|
| Play / Stop | Starts and stops the internal transport. In the standalone application, the **Space** key does the same. |
| Host Sync | When on, ArpeVST Pro follows the host transport and tempo. When off, or when the host gives no position, it uses its own clock, started by Play. |
| BPM | Tempo of the internal clock, 40 to 240 BPM. Drag the bar, use the wheel, or double-click to reset to 120. |
| Presets | Lists the presets saved in `Documents/ArpeVST Pro/Presets`. Choose one to load it. |
| Save | Saves the current settings and progression as a `.arpepreset` file. |
| Load | Loads a `.arpepreset` file from any folder. |
| Panic | Releases every sounding note at once. |
| About (i) | Shows the version, the copyright, the license summary and the third-party notices. |

Presets store every parameter and the progression. They do not store the window size. The installer adds 62 factory
presets in nine categories (Jazz, Blues, Latin, Pop, Electronic, Cinematic, Ambient, Classical and Live) to the
read-only folder `ProgramData/MetaGLSL/ArpeVST Pro/Factory Presets`. They cover every improviser style, every
combination of bass, comping and drums, and every interaction mode. The 20 presets of version 1 are kept with matching
instruments; their voices and arpeggio play exactly as before.

## Chord strip

The strip above the canvas shows the previous chord, the current chord in amber and the next chord in green. The bar
underneath fills up until the next chord change.

## Canvas

Time flows from right to left. The amber vertical line is the playhead. The canvas shows 4 beats behind it and 8 beats
ahead of it. Pitch rises from bottom to top, aligned with the keyboard ruler on the left.

- Rows tinted amber belong to the current chord. Rows faintly tinted belong to its scale. Rows tinted green, after
  the chord change, belong to the next chord. Vertical lines mark beats, and brighter lines mark bars.
- Each voice has its own colour. Its past notes fade away behind the playhead. Its planned path to the next chord is
  dashed, from the playhead to a pulsing green ring on its target note at the chord change.
- Cyan dots joined by arcs are the arpeggio notes.
- Magenta comets are the improvised notes; the tail shows the note length.
- Notes glow briefly as they pass the playhead.

If the graphics driver does not provide OpenGL 3.2, the canvas shows "Visual engine unavailable" and the reason. MIDI
and sound are not affected.

## Keyboard ruler

The vertical keyboard on the left of the canvas shows the pitch range drawn by the canvas. The keys of the current
chord are lit in amber. Every C is labelled. The range covers the voice range and the improvisation range, with two
extra semitones on each side.

## Voice paths

One column per voice, in the colour of that voice. Columns beyond the **Voices** count are disabled.

| Control | Description |
|---------|-------------|
| Voice N Path | How voice N moves to its target note at the next chord. |
| Current → target | The note the voice plays now and the note it moves to at the next chord. |

Path styles:

| Style | Movement |
|-------|----------|
| Auto | Chooses a style from the distance: none → Direct, 1 or 2 semitones from a seventh → Suspension, other 1 or 2 → Approach, 3 to 5 → Scale Walk, 6 or more → Enclosure. |
| Direct | Holds the note and jumps to the target at the chord change. |
| Scale Walk | Walks through the notes of the current scale between the note and the target. |
| Chromatic | Walks through the semitones between the note and the target. |
| Approach | Plays the semitone next to the target just before the chord change. |
| Enclosure | Plays the scale note above the target, then the semitone below it, then the target. |
| Suspension | Holds the note past the chord change, then resolves to the target. |

## Progression editor

| Control | Description |
|---------|-------------|
| Progression text | Type the chords separated by spaces or `|`, then press **Return** or click **Apply**. |
| Apply | Applies the text. An unknown chord is outlined in magenta, highlighted in the text and named under the field. |
| Factory progressions | Replaces the progression with one of 18 named built-in progressions, from a ii-V-I to a 12-bar blues, a bossa and a modulating cinematic sequence. |
| Chord tiles | One tile per chord. Click a tile to select that chord. |
| − / + | Shortens or lengthens the selected chord by one beat, from 1 to 16 beats. |
| Delete | Removes the selected chord. A progression keeps at least two chords. |
| −1 / +1 | Transposes the whole progression down or up one semitone. |
| I-V | Shows the chords as Roman numerals in the analysed key, or as chord names again. |
| Form | Opens the form editor: click a section tile to append it to the form, click a form step to remove it, and set how many times each group of chords repeats. |
| Palette | Shows the seven diatonic chords of the analysed key. Click one to insert it after the selected chord. |
| Import | Reads a MIDI file and detects one chord per half bar, merging repeated chords. Drums on channel 10 are ignored. |

Chord syntax: a root `A` to `G`, an optional `#` or `b`, a quality, an optional `/bass` note and an optional `:beats`
length (4 beats by default). For example: `Dm7 G7 Cmaj7:8 A7b9/E:2`.

The progression text also accepts:

| Syntax | Example | Meaning |
|--------|---------|---------|
| Section | `[A] Dm7 G7 Cmaj7:8 [B] Em7 A7 Dm7 G7` | Names a section. Without a form, the sections play in written order. |
| Form | `; A A B A` | After a `;`, the order in which the sections play. |
| Repeat | `Dm7 G7 x2` | Repeats the chords since the start of the section or since the previous repeat, up to 16 times. |
| Key | `key=Bb`, `key=Ebm` | Sets the key for the Roman numerals that follow. |
| Roman numeral | `ii7 V7 Imaj7 bVII7 #IVm7b5` | A degree of the key with an optional `b` or `#`. Upper case takes any quality symbol; lower case means minor and takes `7`, `6`, `maj7`, `m7b5`, `dim` or `dim7`. |
| Scale | `Dm7(dorian)`, `G7(altered):2` | Forces the scale used by the improviser on that chord. |

After expansion a progression holds at most 256 chords. Scale names: `ionian`, `dorian`, `mixolydian`, `lydian`,
`aeolian`, `melodicMinor`, `locrianNatural2`, `altered`, `wholeTone`, `wholeHalf`, `halfWhole`, `phrygian`, `locrian`,
`harmonicMinor`, `phrygianDominant`, `lydianDominant`, `lydianAugmented`, `majorPentatonic`, `minorPentatonic`,
`blues`, `majorBlues`, `bebopDominant`, `bebopMajor`, `bebopDorian`.

| Quality | Symbol | Quality | Symbol |
|---------|--------|---------|--------|
| Major | (none) | Dominant 7 | `7` |
| Minor | `m` | Dominant 7 flat 9 | `7b9` |
| Diminished | `dim` | Altered | `7alt` |
| Augmented | `aug` | Dominant 7 sus 4 | `7sus4` |
| Sus 2 | `sus2` | Minor 7 | `m7` |
| Sus 4 | `sus4` | Minor major 7 | `mMaj7` |
| Six | `6` | Half-diminished | `m7b5` |
| Minor six | `m6` | Diminished 7 | `dim7` |
| Major 7 | `maj7` | Major 7 sharp 11 | `maj7#11` |

## Harmony tab

| Control | Range | Description |
|---------|-------|-------------|
| Sustain Voices | on / off | Plays the moving voices as sustained notes. |
| Chord Source | Progression, Live MIDI | Plays the progression, or the chords held on the MIDI input. Live chords need at least three different notes. |
| Live Quantize | Off, 1/4, 1/2, 1 Bar | With Live MIDI, when a newly played chord takes over: at once, or at the next quarter note, half note or bar. |
| Voice Leading | Proximity, Resolution Rules, Probabilistic | Proximity moves every voice as little as possible. Resolution Rules also favours common tones, sevenths resolving down and leading tones resolving up. Probabilistic picks among good solutions at random. |
| Path Rate | 1/4 to 1/32 | Note value of the steps on the voice paths. |
| Voices | 3 to 8 | Number of voices. |
| Low Note | 24 to 72 | Lowest note of the voices. |
| High Note | 60 to 108 | Highest note of the voices. The range always spans at least two octaves. |
| Temperature | 0.1 to 8 | With Probabilistic voice leading: low values stay close to the best solution, high values vary more. |
| Path Span | 0.125 to 1 | Part of each chord, counted back from the chord change, in which the voices move. |

## Arp tab

| Control | Range | Description |
|---------|-------|-------------|
| Arpeggiator | on / off | Turns the arpeggio part on or off. |
| Arp Mode | 10 modes | Up, Down, Up Down, Down Up, Converge (outside in), Diverge (inside out), As Played, Random, Pedal (lowest note alternating with each other note) and Voice Path (each voice in turn, following its path). |
| Arp Rate | 1/4 to 1/32 | Note value of the arpeggio steps, including dotted and triplet values. |
| Velocity Pattern | 6 patterns | Flat, Accent 4, Accent 3, Ramp Up, Ramp Down and Human (small random variations). |
| Octaves | 1 to 4 | Number of octaves the arpeggio spans. |
| Gate | 5 to 100 % | Note length as a share of the step. |
| Ratchet | 1 to 4 | Repeats each step this many times within the step. |
| Swing | 0 to 75 % | Delays every second step. |

## Improv tab

| Control | Range | Description |
|---------|-------|-------------|
| Improviser | on / off | Turns the improvised melody on or off. Off by default. |
| Target Next Chord | on / off | Ends each chord on a note leading to the next chord and starts the next chord on its third. |
| Lock Seed | on / off | When on, the melody repeats identically on every pass of the progression. When off, it changes on every pass. |
| Improv Rate | 1/4 to 1/32 | Note value of the melody grid. |
| Density | 0 to 100 % | How many grid steps are played. Strong beats are played more often. |
| Tension | 0 to 100 % | How often the melody uses the tensions of the chord. |
| Chromaticism | 0 to 100 % | How often the melody uses notes outside the scale. Each one resolves by a semitone. |
| Phrase Length | 1 to 8 bars | Length of each melodic phrase. |
| Rest | 0 to 75 % | Silent part at the end of each phrase. |
| Improv Low | 36 to 84 | Lowest note of the melody. |
| Improv High | 60 to 108 | Highest note of the melody. |
| Seed | 0 to 9999 | Starting point of the random choices. Another seed gives another melody. |

## Output tab

| Control | Range | Description |
|---------|-------|-------------|
| Preview Synth | on / off | Plays the parts through the built-in synth. MIDI is sent either way. On by default in the standalone application, off in the VST3 plug-in. |
| MIDI Routing | By Part, By Voice, Single Channel | MIDI channels of the parts, see the table below. |
| Output Parts | All, Voices, Arp, Improv | Parts sent to the MIDI output and the preview synth. |
| Tone | 0 to 100 % | Brightness of the preview synth. |
| Volume | −60 to +6 dB | Level of the preview synth. |

| MIDI Routing | Voices | Arpeggio | Improvisation |
|--------------|--------|----------|---------------|
| By Part | 3 | 1 | 2 |
| By Voice | voice N on channel N | 9 | 10 |
| Single Channel | 1 | 1 | 1 |

Every sounding note is released when the transport stops or jumps, when the progression, the routing or the output
parts change, and when Panic is pressed.

## Standalone application

The **Options** button chooses the audio device, the MIDI inputs and the MIDI output. Settings and the last state are
restored at the next launch. See the README to send the MIDI output into a DAW, and `docs/DawSetup.md` to route the
parts to other instruments in a DAW.
