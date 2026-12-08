# ArpeVST Pro User Manual

ArpeVST Pro takes a chord progression, or the chords you play live, and turns it into six musical parts:

- **Voices**: every note of the chord moves along its own path towards a note of the next chord.
- **Arp**: an arpeggiator plays over the moving voices.
- **Improv**: a soloist improvises phrases in one of twelve styles, and can listen and answer to what you play.
- **Bass**: a bass line, walking, two-feel, bossa, tumbao, funk and more.
- **Comp**: chord comping with jazz, Latin and pop voicings and rhythms.
- **Drums**: a drummer with twelve grooves and fills.

Every part is sent as MIDI on its own channel, can be heard through the built-in instruments, and can have its own
audio output in the host. The canvas in the middle of the window draws all of it in real time.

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
| < / > | Loads the previous or next preset of the library, factory and user presets in name order. |
| Browse | Opens the preset browser. |
| Presets | Lists the presets saved in `Documents/ArpeVST Pro/Presets`. Choose one to load it. |
| Save | Saves the current settings and progression as a `.arpepreset` file. |
| Load | Loads a `.arpepreset` file from any folder. |
| Undo / Redo | Undoes or redoes the last edit of a control or of the progression. **Ctrl+Z** undoes; **Ctrl+Y** and **Ctrl+Shift+Z** redo. |
| A | Switches between two complete settings, A and B, to compare them. The button shows the active one. |
| A>B | Copies the A settings into B. |
| Inspire | Opens the Inspire panel. |
| Export | Saves the progression, played by every enabled part, as a standard MIDI file. |
| Drag | Drag this button into a host track to drop the same MIDI file there. |
| Capture | Saves the last 64 bars that actually played as a MIDI file. Drag the button into a host track to drop them there. |
| Panic | Releases every sounding note at once. |
| About (i) | Shows the version, the copyright, the license summary and the third-party notices. |

Presets store every parameter and the progression. They do not store the window size, the favourites or the MIDI
learn assignments. The installer adds 92 factory presets in nine categories (Jazz, Blues, Latin, Pop, Electronic,
Cinematic, Ambient, Classical and Live), plus 24 Song presets, to the read-only folder
`ProgramData/MetaGLSL/ArpeVST Pro/Factory Presets`. The library contains 116 presets in total. They cover every
improviser style, every combination of bass, comping and drums, and every interaction mode. The 20 presets of version
1 are kept with matching instruments; their voices and arpeggio play exactly as before.

### Preset browser

| Control | Description |
|---------|-------------|
| Search | Filters by name, tag, description and author. |
| Category buttons | All, Jazz, Blues, Latin, Pop, Electronic, Cinematic, Ambient, Classical and Live. |
| Tag | Shows only the presets with one tag. |
| Source | Factory and user presets, factory only, or user only. |
| Favourites | Shows only your favourite presets. |
| Preset list | Name, category and description. Double-click a preset to load it; rest the mouse on it to read its tags and author. |
| Favourite | Adds the selected preset to the favourites, or removes it. Favourites are marked with a star. |
| Load | Loads the selected preset. |

### MIDI learn

Right-click any control and choose **MIDI Learn**, then move a knob or fader on your MIDI controller: the next control
change on the MIDI input is assigned to that control. The menu then shows the controller and channel. **Forget**
removes the assignment. Assignments are saved with the session, not with presets.

### Inspire

The Inspire panel randomises the settings within musical limits. Lock the sections you want to keep (**Harmony**,
**Arp**, **Improv**, **Band** and **Sound**) and click **Inspire**. Every result can be undone.

### Export and capture

**Export** renders the progression offline, as many times as the **Export Choruses** parameter asks (1 to 16), and
writes one track per enabled part with its name, channel, program, volume and pan, the tempo, the meter and one
marker per chord. The file is identical to what plays in real time. **Capture** keeps the last 64 bars that played,
so an idea can be saved after it happened.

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
- Magenta comets are the improvised notes; the tail shows the note length. The phrase the improviser has planned is
  drawn dimmed ahead of the playhead. Rings mark its target notes, and the notes of a developed motif share an outline
  colour with the motif they come from.
- Notes you play on the lead channel are drawn in white, and a white dashed arc links each of them to the
  improviser's answer.
- The bass line is a stepped line in its own lane above the bottom of the canvas. Comping chords are blocks on their
  pitch rows. Drum hits are ticks rising from the bottom lane; their height follows the velocity.
- Notes glow briefly as they pass the playhead.

The legend beside the chord strip shows the colour of each part, its name and its instrument: the hosted plug-in, the
built-in instrument, or the MIDI channel when the built-in instruments are off. Disabled parts are dimmed.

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

## Song tab

Song Mode builds a complete structured song instead of repeating a short progression. The **Song** tab contains:

- **Base Note** and **Mode**: Major, Minor, Dorian or Mixolydian.
- **Source**, **Style** and **Form**: style templates or My Progression, plus a built-in form or Custom.
- **Length**: target length in seconds or bars, with Fit Duration, tempo and a plan label showing the actual duration.
- **Parts**: counts and lengths for intro, verse, pre-chorus, chorus, bridge, solo, breakdown and outro.
- **Seed** and end behaviour: Stop, Loop or Hold Last Chord.
- **Drums**: groove, complexity, fill frequency, bass lock, ghost notes, open hats, fill style, variation, feel,
  humanize and song awareness.

The timeline draws one proportionally sized block per section. A popup menu changes type, duplicates or deletes a
block, adjusts its length or sets a transition. Section edits change the form to Custom.

The section matrix enables or disables each of the six parts in each section type. Reset restores the default profile.

In Live MIDI chord source, the Song tab warns that Song Mode needs the Progression chord source and disables the
Song controls until the source is changed.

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

The controls are grouped in six sections.

**Improviser**

| Control | Range | Description |
|---------|-------|-------------|
| Improviser | on / off | Turns the improvised melody on or off. Off by default. |
| Target Next Chord | on / off | Ends each chord on a note leading to the next chord and starts the next chord on a strong tone. |
| Improv Rate | 1/4 to 1/32 | Note value of the melody grid. |
| Safety | Strict, Resolved Chromatic, Free | Which notes the soloist may play, see Safety below. Strict is the default. |
| Expression | on / off | Adds pitch bends into and out of notes, and vibrato on long notes through the modulation wheel (CC 1). |
| Bend Range | 1 to 12 semitones | Must match the pitch bend range of the instrument that plays the improv part. |
| Solo Build | on / off | Builds the solo over several bars: sparse and calm at first, then denser, higher and more intense. |
| Build Bars | 8 to 128 | Length of one solo build. |

**Character**

| Control | Range | Description |
|---------|-------|-------------|
| Improv Style | 12 styles | Vocabulary, rhythm and phrasing of the soloist, see the table below. |
| Intensity | 0 to 100 % | Overall energy: density, range and accents. |
| Creativity | 0 to 100 % | How far the soloist departs from the safest choices. |
| Motif | 0 to 100 % | How often phrases reuse and develop an earlier motif: repeated, sequenced, inverted, reversed, stretched, shortened, displaced, fragmented or extended. |
| Syncopation | 0 to 100 % | How often notes start off the beat. |
| Rhythm Variety | 0 to 100 % | How many different rhythmic cells a phrase uses. |
| Leaps | 0 to 100 % | How often the melody jumps instead of moving by step. |

**Shape**

| Control | Range | Description |
|---------|-------|-------------|
| Articulation | Staccato, Normal, Legato | Note lengths. |
| Density | 0 to 100 % | How many grid steps are played. Strong beats are played more often. |
| Tension | 0 to 100 % | How often the melody uses the tensions of the chord. |
| Chromaticism | 0 to 100 % | How often the melody uses notes outside the scale, as approach notes and enclosures. |
| Phrase Length | 1 to 8 bars | Length of each melodic phrase. Phrases are grouped in pairs: a question and its answer. |
| Rest | 0 to 75 % | Silent part at the end of each phrase. |
| Feel | −20 to +20 ms | Plays ahead of the beat (negative) or behind it (positive). |
| Humanize | 0 to 100 % | Small variations of timing and velocity. |

**Range**: **Improv Low** (36 to 84) and **Improv High** (60 to 108). Drag a key of the small keyboard to move the
nearest end of the range.

**Interaction**

| Control | Range | Description |
|---------|-------|-------------|
| Interaction | 5 modes | How the improviser reacts to the notes you play, see the table below. |
| Trade Bars | 2, 4, 8 | Length of each turn in Trade mode. |
| Harmony | Third, Sixth | Interval below your note in Harmony mode. |
| Lead Channel | Any, 1 to 16 | MIDI input channel of the notes you play as the lead. |
| Split Note | 0 to 127 | With Live MIDI chords on the same channel, notes from the split note up are the lead and notes below are the chords. |

**Seed**: **Lock Seed** repeats the same solo on every pass of the progression; when off, the solo changes on every
pass. **Seed** (0 to 9999) is the starting point of the random choices. **New Idea** picks a new seed, and the history
buttons recall the last seeds.

| Style | Character |
|-------|-----------|
| Bebop | Swung eighth-note lines, chord tones on the beat, chromatic approach notes and enclosures. |
| Ballad | Slow, lyrical phrases with long notes, space and expressive bends. |
| Blues | Blues scale, repeated riffs, call and answer within the phrase. |
| Modal | Scale colour over long chords, wider intervals and fourths. |
| Latin | Straight eighths with syncopated, clave-like accents. |
| Funk | Short sixteenth-note figures, ghost notes and repeated cells. |
| Pop | Singable phrases, mostly by step, on the chord tones. |
| Rock | Pentatonic phrases, driving eighths and bends. |
| Ambient | Sparse, long notes and wide rests. |
| Classical | Scale runs, arpeggios and clear cadences. |
| Cinematic | Broad melodic arcs that rise towards the climax of the phrase. |
| Lo-Fi | Laid-back, behind the beat, short phrases with jazz colours. |

| Interaction | Behaviour |
|-------------|-----------|
| Off | The improviser plays on its own. |
| Listen | The improviser keeps away from your register and thins out while you play. |
| Call & Response | The improviser rests while you play a phrase, then answers with its rhythm. It plays alone when you are silent. |
| Trade | You and the improviser take turns of **Trade Bars** bars. The improviser develops your last phrase in its turn. |
| Harmony | Every note you play is doubled a third or a sixth below with a chord tone. While you rest, the improviser solos. |

### How the improviser decides

The soloist plans one phrase at a time, before the first note of the phrase sounds.

- **Chord function.** Each chord is read in its key: its degree, whether it resolves to the next chord, whether it is a
  secondary, substitute or backdoor dominant, and which scale fits. A scale chosen in the progression editor wins over
  the automatic one.
- **Phrase goals.** A phrase has a contour, a climax, target notes on chord changes and an ending. Targets are chord or
  guide tones, endings favour stable notes, and the notes in between lead towards them.
- **Style.** The style sets rhythm cells, phrase length, preferred scales, ornaments, register, articulation and
  dynamics.
- **Interaction.** While you play, the soloist can leave your register, answer your phrase, take turns or harmonise
  your line. When the band plays, it avoids clashing with the sounding notes.

The same settings, progression and seed always give the same solo, live and in the exported MIDI file.

### Safety

| Safety | What it guarantees | What it does not guarantee |
|--------|--------------------|----------------------------|
| Strict | Every note belongs to the chord, its approved tensions or its scale, stays in the range, and is shortened or moved at a chord change where it would be wrong. | That the line is good music. A correct note can still be dull or poorly placed. |
| Resolved Chromatic | As Strict, plus short chromatic notes off the beat that move by a semitone to a chord tone. | That every listener hears the chromatic notes as intended. |
| Free | The melody rules of version 2.0.0, kept so that older sessions sound the same. | Any check of the notes. |

Safety is independent of Creativity, Chromaticism, the style and the phrase settings. "In key" does not mean
"musically convincing": judge the result by ear, and change the seed or the style when a phrase does not work.

Sessions and presets saved before version 2.1.0 open with **Free**. Factory presets use **Strict**.

## Band

The bass, comping and drum parts follow the progression, or the live chords, and the meter. Turn them on in the
**On** column of the Mixer tab. Their settings are host-automatable parameters, set by the factory presets and by
Inspire, and saved with every preset and session.

| Parameter | Range | Description |
|-----------|-------|-------------|
| Meter | 2/4, 3/4, 4/4, 5/4, 6/8, 7/8, 9/8, 12/8 | Meter of the band, the bars of the canvas and the exported MIDI file. |
| Bass Style | Walking, Two-Feel, Root Eighths, Bossa, Tumbao, Funk, Pedal, Follow Style | Bass pattern. Follow Style matches the improviser style. |
| Bass Low / Bass High | 24 to 48 / 43 to 72 | Range of the bass line. |
| Comp Pattern | Sustained, Charleston, Swing Comp, Bossa, Pop Eighths, Stabs, Offbeat Skank, Arpeggiated Pad, Follow Style | Comping rhythm. |
| Voicing | Shell, Rootless A, Rootless B, Close, Drop 2, Quartal, Triad | Comping chord voicing. Voices move smoothly from chord to chord. |
| Comp Low / Comp High | 40 to 72 / 60 to 96 | Range of the comping chords. |
| Comp Density | 0 to 100 % | How many comping hits are played. |
| Groove | Swing, Jazz Brushes, Bossa, Samba, Funk, Pop, Rock, Half-Time, Shuffle, Ballad, Lo-Fi, Ambient Pulse, Follow Style | Drum groove. |
| Fill Every | 4, 8, 16 bars | How often the drummer plays a fill. |
| Complexity | 0 to 100 % | Ghost notes and variations in the groove. |

## Mixer tab

One vertical channel strip per part, colour-coded for the part. Each strip has On, Mute and Solo switches, routing and
instrument controls, a vertical level fader and segmented level meter. Scroll horizontally to move between all six
strips; the vertical scrollbar appears when the editor is too short to show a full strip.

| Control | Range | Description |
|--------|-------|-------------|
| On | on / off | Turns the part on or off. |
| Mute / Solo | on / off | Silences the part, or plays only the soloed parts. Muting a part releases its notes. |
| Channel | 1 to 16 | MIDI channel of the part with the **Custom** routing. |
| Program | General MIDI | Program change sent before the first note. Type in the search field to find a program. The drums use the General MIDI drum kits. |
| Transpose | −24 to +24 | Transposes the part, in semitones. |
| Velocity | 25 to 150 % | Scales the velocities of the part. |
| MIDI Volume / MIDI Pan | 0 to 127 / −64 to +63 | Sent as controllers 7 and 10. |
| Instrument | 18 instruments | Built-in instrument of the part. |
| Level | −60 to +6 dB | Level of the built-in instrument. |
| Pan | −100 to +100 | Pan of the built-in instrument. |
| Reverb / Delay | 0 to 100 % | Send levels to the shared reverb and delay. |
| Meter | | Level of the built-in instrument of the part. |

Built-in instruments: Electric Piano, Felt Keys, Drawbar Organ, Warm Pad, String Ensemble, Brass Section, Glass Bells,
Marimba, Vibraphone, Nylon Pluck, Mellow Lead, Saw Lead, Breath Flute, Upright Bass, Synth Bass, Sub Bass, Drum Kit and
Classic Preview, the preview synth of version 1. Presets saved with version 1 use Classic Preview for every part.

## Output tab

| Control | Range | Description |
|---------|-------|-------------|
| Preview Synth | on / off | Plays the parts through the built-in instruments. MIDI is sent either way. On by default in the standalone application, off in the VST3 plug-in. |
| MIDI Routing | By Part, By Voice, Single Channel, Custom | MIDI channels of the parts, see the table below. |
| Output Parts | All, Voices, Arp, Improv | Parts sent to the MIDI output and the instruments, as in version 1. The Mixer mute and solo buttons do the same for all six parts. |
| Tone | 0 to 100 % | Brightness of the built-in instruments. |
| Volume | −60 to +6 dB | Master level of the built-in instruments. |
| Reverb Size / Reverb Level | 0 to 100 % | Size and return level of the shared reverb. |
| Delay Time / Delay Feedback | 1/8, 1/8D, 1/4 / 0 to 90 % | Tempo-synced shared delay. |

| MIDI Routing | Voices | Arp | Improv | Bass | Comp | Drums |
|--------------|--------|-----|--------|------|------|-------|
| By Part | 3 | 1 | 2 | 4 | 5 | 10 |
| By Voice | voice N on channel N | 9 | 10 | 4 | 5 | 10 |
| Single Channel | 1 | 1 | 1 | 1 | 1 | 10 |
| Custom | Mixer channel | Mixer channel | Mixer channel | Mixer channel | Mixer channel | Mixer channel |

In the VST3 plug-in, every part also has its own stereo audio output, named after the part, next to the main output.
See `docs/DawSetup.md`.

Every sounding note is released when the transport stops or jumps, when the progression, the routing or the output
parts change, when a part is muted, when a part changes MIDI device, on bypass, when Panic is pressed and when the
application or the host closes. When two parts play the same note on the same channel, the note is held until both
release it.

## Standalone application

The **Options** button chooses the audio device, the MIDI inputs and the MIDI output. Settings and the last state are
restored at the next launch. See the README to send the MIDI output into a DAW, and `docs/DawSetup.md` to route the
parts to other instruments in a DAW.

The **Standalone** tab gives each part:

| Control | Description |
|---------|-------------|
| MIDI Output | Sends the part to its own MIDI device instead of the global MIDI output. Notes still sounding on the old device are released. |
| Instrument Slot | Hosts a VST3 instrument for the part. **Load** lists the instruments found by **Scan Instruments**; **Open Editor** opens the instrument window; **Bypass** and **Remove** do what they say. |

The hosted instruments and the MIDI devices are saved with the standalone settings.
