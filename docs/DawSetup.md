# DAW Setup

## Whole-song MIDI export

When Song Mode is on, **Export** and **Drag** write the complete Song Plan, not only repeated progressions. The
conductor track contains tempo, meter, key signature and one marker at every section start:
`Intro`, `Verse N`, `Pre-Chorus N`, `Chorus N`, `Bridge N`, `Solo N`, `Breakdown N` or `Outro`.

The file has one track for each enabled part and ends exactly at the last bar of the plan. In the host, import the
conductor track to align tempo and section markers, then assign each part track to the channel or instrument used for
that part.

ArpeVST Pro is a VST3 instrument that plays its own instruments and sends MIDI on the channels set by
**MIDI Routing**. To play the six parts on other instruments, route the MIDI output of ArpeVST Pro to other tracks.

| MIDI Routing | Voices | Arp | Improv | Bass | Comp | Drums |
|--------------|--------|-----|--------|------|------|-------|
| By Part | 3 | 1 | 2 | 4 | 5 | 10 |
| By Voice | voice N on channel N | 9 | 10 | 4 | 5 | 10 |
| Single Channel | 1 | 1 | 1 | 1 | 1 | 10 |
| Custom | Mixer channel | Mixer channel | Mixer channel | Mixer channel | Mixer channel | Mixer channel |

## Per-part channels and program changes

Choose **Custom** in **MIDI Routing** to give each part the channel set in the **Channel** column of the Mixer tab.
The **Program** column chooses a General MIDI program, or a General MIDI drum kit for the drums; with **None**, no
program change is sent. When the transport starts, each part sends its bank select (controllers 0 and 32), its program
change, its **MIDI Volume** (controller 7) and its **MIDI Pan** (controller 10) on its channel, before the first note.
A multitimbral General MIDI instrument on one track can then play all six parts with the right sounds.

The **Transpose** and **Velocity** columns change the MIDI notes too, so a part can be moved into the range of the
receiving instrument.

## MIDI drag and drop

The **Drag** button of the header holds the progression, played by every enabled part, as a standard MIDI file with
one track per part. Drag it onto the arrangement of the host: most hosts create one track or clip per part. **Capture**
holds the last 64 bars that actually played and is dragged the same way. **Export** and a click on **Capture** save
the same files to disk instead.

In every host:

1. Insert ArpeVST Pro on an instrument track.
2. Turn **Preview Synth** off if only the routed instruments should sound.
3. Create one instrument track per part and route the MIDI as described below.

When a host merges plug-in MIDI onto one channel, use one ArpeVST Pro instance per part instead. Give every instance
the same progression and settings, keep **Lock Seed** and **Host Sync** on, and set **Output Parts** to Voices, Arp or
Improv on each instance. The instances stay musically identical, so each one can drive its own track.

## Cubase

1. Insert ArpeVST Pro on an instrument track.
2. On each destination MIDI or instrument track, set the input routing to **ArpeVST Pro** (MIDI output of the plug-in).
3. Set the destination track to the channel of its part, or filter the channel with the Input Transformer.
4. Enable monitoring on the destination tracks.

## Ableton Live

Live merges the MIDI output of a plug-in onto channel 1, so use one instance per part.

1. Create one MIDI track per part and insert ArpeVST Pro on each.
2. On each instance, set **Output Parts** to one part and turn **Preview Synth** off.
3. Create one instrument track per part. Set **MIDI From** to the track that hosts the matching ArpeVST Pro instance
   and choose **ArpeVST Pro** in the second menu.
4. Set **Monitor** to **In** on the destination tracks.

## FL Studio

1. Load ArpeVST Pro in the Channel Rack.
2. In the plug-in wrapper, open **Processing** and set **Output port** to a free MIDI port number.
3. In each destination instrument, set **Input port** to the same number.
4. Each destination instrument receives the channel that matches its part. Select it in the destination plug-in or in
   its MIDI channel setting.

## Studio One

1. Insert ArpeVST Pro on an instrument track.
2. On each destination instrument track, set the input to **ArpeVST Pro** and choose the channel of its part.
3. Enable monitoring on the destination tracks.

## Reaper

1. Insert ArpeVST Pro on a track.
2. Open the routing window of that track and add a send to each destination track.
3. Disable the audio part of the send, keep **MIDI: All**, and set the source channel to the channel of the part.
4. Enable monitoring on the destination tracks.

## Bitwig Studio

1. Insert ArpeVST Pro on an instrument track.
2. On each destination instrument track, set the note input to the track that hosts ArpeVST Pro.
3. Insert a Note Filter or Channel Filter device that keeps only the channel of the part.
4. Enable monitoring on the destination tracks.

## Cakewalk

1. Insert ArpeVST Pro as a soft synth and enable **MIDI Output** in its plug-in menu.
2. On each destination MIDI or instrument track, set the input to **ArpeVST Pro** and choose the channel of its part.
3. Enable input echo on the destination tracks.

## Per-part audio outputs

The internal sound engine plays every part on its own instrument. Besides the **Main** stereo output, the VST3 offers
six stereo outputs named **Voices**, **Arp**, **Improv**, **Bass**, **Comp** and **Drums**. They are disabled by
default. When the host enables the output of a part, that part plays only there, dry. Every other part, and the
reverb and delay returns of all parts, stay on **Main**. The Standalone has the **Main** output only.

### Cubase

1. In the VST Instruments window, open the output menu of ArpeVST Pro.
2. Activate the outputs of the parts to separate. Each one gets its own channel in the MixConsole.

### Ableton Live

1. Insert ArpeVST Pro on a MIDI track.
2. Create one audio track per part. Set **Audio From** to the ArpeVST Pro track and choose the output of the part,
   for example **Bass**.
3. Set the monitoring of these audio tracks to **In**.

### FL Studio

1. Open the plug-in wrapper settings and the **Processing** tab.
2. Assign each output of ArpeVST Pro to its own mixer track.

### Studio One

1. In the instrument panel of ArpeVST Pro, open the **Outputs** list.
2. Tick the outputs of the parts to separate. Each one appears as a channel in the console.

### Reaper

1. Open the I/O routing of the FX window and raise the number of track channels to 14.
2. Map each part output to its pair of track channels.
3. Add one track per part and receive the matching channel pair from the ArpeVST Pro track.

### Bitwig Studio

1. In the device chain of ArpeVST Pro, show the additional outputs.
2. Add a chain or a track for each part output to separate.

### Cakewalk

1. Insert ArpeVST Pro with **All Synth Audio Outputs: Stereo** checked in the Insert Soft Synth Options.
2. Each enabled output appears as its own synth track.

## Host compatibility

These steps follow the documented routing features of each host. Compatibility with each host and version is verified
by the owner, Patrick JAILLET - MetaGLSL.
