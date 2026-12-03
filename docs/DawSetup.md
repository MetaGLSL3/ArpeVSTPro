# DAW Setup

ArpeVST Pro is a VST3 instrument that plays its own preview synth and sends MIDI on the channels set by
**MIDI Routing**. To play the voices, the arpeggio and the improvisation on other instruments, route the MIDI output of
ArpeVST Pro to other tracks.

| MIDI Routing | Voices | Arpeggio | Improvisation |
|--------------|--------|----------|---------------|
| By Part | 3 | 1 | 2 |
| By Voice | voice N on channel N | 9 | 10 |
| Single Channel | 1 | 1 | 1 |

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

## Host compatibility

These steps follow the documented routing features of each host. Compatibility with each host and version is verified
by the owner, Patrick JAILLET - MetaGLSL.
