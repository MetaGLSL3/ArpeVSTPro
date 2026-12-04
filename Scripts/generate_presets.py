import pathlib
import sys
from xml.sax.saxutils import quoteattr

OUTPUT_FOLDER = pathlib.Path(__file__).resolve().parent.parent / "Presets"
PRESET_EXTENSION = ".arpepreset"
SCHEMA_VERSION = "1"
VOICE_COUNT_MAXIMUM = 8
MINIMUM_RANGE_WIDTH = 24

RATES = ["1/4", "1/4T", "1/8", "1/8D", "1/8T", "1/16", "1/16D", "1/16T", "1/32"]
PATH_STYLES = ["Auto", "Direct", "Scale Walk", "Chromatic", "Approach", "Enclosure", "Suspension"]
ARP_MODES = ["Up", "Down", "Up Down", "Down Up", "Converge", "Diverge", "As Played", "Random", "Pedal", "Voice Path"]
VELOCITY_PATTERNS = ["Flat", "Accent 4", "Accent 3", "Ramp Up", "Ramp Down", "Human"]
LEADING_MODES = ["Proximity", "Resolution Rules", "Probabilistic"]
CHORD_SOURCES = ["Progression", "Live MIDI"]
LIVE_QUANTIZE = ["Off", "1/4", "1/2", "1 Bar"]
ROUTINGS = ["By Part", "By Voice", "Single Channel"]
OUTPUT_PARTS = ["All", "Voices", "Arp", "Improv"]

CHOICES = {
    "chordSource": CHORD_SOURCES,
    "liveQuantize": LIVE_QUANTIZE,
    "leadingMode": LEADING_MODES,
    "pathRate": RATES,
    "arpMode": ARP_MODES,
    "arpRate": RATES,
    "arpVelocity": VELOCITY_PATTERNS,
    "improvRate": RATES,
    "routing": ROUTINGS,
    "outputPart": OUTPUT_PARTS,
}
CHOICES.update({f"voice{voice}Style": PATH_STYLES for voice in range(1, VOICE_COUNT_MAXIMUM + 1)})

RANGES = {
    "bpm": (40.0, 240.0),
    "voiceCount": (3, 8),
    "lowNote": (24, 72),
    "highNote": (60, 108),
    "temperature": (0.1, 8.0),
    "pathSpan": (0.125, 1.0),
    "arpOctaves": (1, 4),
    "arpGate": (5.0, 100.0),
    "arpRatchet": (1, 4),
    "swing": (0.0, 75.0),
    "density": (0.0, 100.0),
    "tension": (0.0, 100.0),
    "chromatic": (0.0, 100.0),
    "phraseBars": (1, 8),
    "rest": (0.0, 75.0),
    "improvLow": (36, 84),
    "improvHigh": (60, 108),
    "seed": (0, 9999),
    "synthTone": (0.0, 100.0),
    "volume": (-60.0, 6.0),
}

SWITCHES = {"play", "hostSync", "voicesOn", "arpOn", "improvOn", "approach", "seedLock", "synthOn"}

DEFAULTS = {
    "play": False,
    "hostSync": True,
    "bpm": 120.0,
    "chordSource": "Progression",
    "liveQuantize": "1/4",
    "voiceCount": 4,
    "lowNote": 48,
    "highNote": 84,
    "leadingMode": "Resolution Rules",
    "temperature": 1.0,
    "pathSpan": 0.25,
    "pathRate": "1/16",
    "voicesOn": True,
    "arpOn": True,
    "arpMode": "Up",
    "arpRate": "1/8",
    "arpOctaves": 2,
    "arpGate": 70.0,
    "arpRatchet": 1,
    "arpVelocity": "Accent 4",
    "swing": 0.0,
    "improvOn": True,
    "improvRate": "1/16",
    "density": 45.0,
    "tension": 50.0,
    "chromatic": 20.0,
    "approach": True,
    "phraseBars": 2,
    "rest": 25.0,
    "improvLow": 60,
    "improvHigh": 96,
    "seed": 1,
    "seedLock": True,
    "routing": "By Part",
    "outputPart": "All",
    "synthOn": True,
    "synthTone": 60.0,
    "volume": -12.0,
}
DEFAULTS.update({f"voice{voice}Style": "Auto" for voice in range(1, VOICE_COUNT_MAXIMUM + 1)})


def voice_styles(*styles):
    return {f"voice{index}Style": style for index, style in enumerate(styles, start=1)}


PRESETS = [
    ("Jazz ii-V-I", "Dm7 G7 Cmaj7:8 Em7 A7b9 Dm7 G7alt Cmaj7:8", {
        "bpm": 132.0, "swing": 58.0, "arpMode": "Up Down", "arpVelocity": "Human", "arpGate": 55.0,
        "improvRate": "1/8T", "tension": 60.0, "chromatic": 30.0, "seed": 132,
    }),
    ("Minor Blues", "Cm7:8 Fm7:8 Cm7:8 Abmaj7 G7alt Cm7:8", {
        "bpm": 96.0, "swing": 50.0, "arpMode": "Pedal", "arpRate": "1/8T", "arpVelocity": "Accent 3",
        "improvRate": "1/8T", "density": 55.0, "chromatic": 40.0, "tension": 45.0, "seed": 412,
    }),
    ("Bossa Evening", "Cmaj7 A7b9 Dm7 G7sus4 Em7 A7 Dm7 G7", {
        "bpm": 128.0, "arpRate": "1/16", "arpVelocity": "Accent 3", "arpGate": 50.0, "arpOctaves": 1,
        "improvRate": "1/8", "density": 40.0, "tension": 65.0, "leadingMode": "Proximity", "seed": 2048,
    }),
    ("Pop Anthem", "C G Am F", {
        "bpm": 118.0, "arpMode": "Up", "arpRate": "1/8", "arpOctaves": 2, "arpGate": 65.0,
        "density": 35.0, "tension": 20.0, "chromatic": 5.0, "phraseBars": 4, "seed": 77,
    }),
    ("Neo Soul Haze", "Ebmaj7 Dm7 Cm7 Fm7 Bb7sus4", {
        "bpm": 84.0, "voiceCount": 5, "swing": 30.0, "arpRate": "1/16", "arpVelocity": "Human",
        "arpGate": 45.0, "tension": 75.0, "chromatic": 25.0, "rest": 35.0, "synthTone": 40.0, "seed": 905,
    }),
    ("Cinematic Rise", "Dm Bb F C/E Dm Bb C:8", {
        "bpm": 90.0, "voiceCount": 6, "lowNote": 40, "highNote": 88, "arpMode": "Diverge", "arpRate": "1/16",
        "arpOctaves": 3, "arpVelocity": "Ramp Up", "pathSpan": 0.5, "density": 30.0, "tension": 35.0,
        "chromatic": 10.0, "phraseBars": 4, "seed": 314,
        **voice_styles("Scale Walk", "Scale Walk", "Scale Walk", "Scale Walk", "Scale Walk", "Scale Walk"),
    }),
    ("Ambient Drift", "Cmaj7:8 Fmaj7#11:8 Am7:8 Gsus2:8", {
        "bpm": 70.0, "voiceCount": 5, "leadingMode": "Probabilistic", "temperature": 2.0, "pathSpan": 1.0,
        "pathRate": "1/8", "arpMode": "Random", "arpRate": "1/8D", "arpGate": 100.0, "arpVelocity": "Human",
        "arpOctaves": 3, "density": 15.0, "rest": 60.0, "phraseBars": 4, "improvRate": "1/8",
        "synthTone": 30.0, "seed": 7070,
        **voice_styles("Chromatic", "Scale Walk", "Chromatic", "Scale Walk", "Chromatic"),
    }),
    ("Trance Gate", "Am:8 F:8 C:8 G:8", {
        "bpm": 138.0, "arpMode": "Up", "arpRate": "1/16", "arpGate": 35.0, "arpOctaves": 3,
        "arpVelocity": "Accent 4", "improvOn": False, "synthTone": 80.0, "seed": 138,
    }),
    ("Ratchet Machine", "Em C G D", {
        "bpm": 124.0, "arpMode": "Pedal", "arpRate": "1/16", "arpRatchet": 2, "arpGate": 40.0,
        "arpVelocity": "Accent 4", "arpOctaves": 1, "density": 25.0, "rest": 40.0, "synthTone": 75.0,
        "seed": 2424,
    }),
    ("Baroque Sequence", "C G/B Am Em/G F C/E Dm G", {
        "bpm": 100.0, "leadingMode": "Proximity", "arpMode": "Down", "arpRate": "1/16", "arpVelocity": "Accent 4",
        "arpGate": 80.0, "density": 60.0, "tension": 10.0, "chromatic": 5.0, "phraseBars": 2, "rest": 10.0,
        "seed": 1685, **voice_styles("Direct", "Direct", "Direct", "Direct"),
    }),
    ("Gospel Turnaround", "C E7/B Am7 C7/G Fmaj7 F#dim7 C/G A7 Dm7 G7", {
        "bpm": 76.0, "voiceCount": 6, "lowNote": 43, "highNote": 79, "swing": 40.0, "arpMode": "Up Down",
        "arpRate": "1/8T", "arpVelocity": "Human", "tension": 55.0, "chromatic": 30.0, "seed": 1976,
    }),
    ("Dark Minor", "Cm Abmaj7 Fm7 G7b9", {
        "bpm": 96.0, "arpMode": "Converge", "arpRate": "1/16", "arpVelocity": "Ramp Down", "chromatic": 50.0,
        "tension": 60.0, "improvLow": 55, "improvHigh": 84, "synthTone": 35.0, "seed": 666,
        **voice_styles("Approach", "Enclosure", "Approach", "Enclosure"),
    }),
    ("Three Tonic Cycles", "Bmaj7:2 D7:2 Gmaj7:2 Bb7:2 Ebmaj7 Am7:2 D7:2 Gmaj7:2 Bb7:2 Ebmaj7:2 F#7:2 Bmaj7 "
     "Fm7:2 Bb7:2 Ebmaj7 Am7:2 D7:2 Gmaj7 C#m7:2 F#7:2 Bmaj7 Fm7:2 Bb7:2 Ebmaj7 C#m7:2 F#7:2", {
        "bpm": 160.0, "arpRate": "1/8", "arpMode": "Voice Path", "arpOctaves": 1, "improvRate": "1/8",
        "density": 60.0, "tension": 55.0, "chromatic": 25.0, "pathSpan": 0.5, "seed": 1959,
    }),
    ("Dorian Groove", "Dm7:8 Em7:8", {
        "bpm": 110.0, "arpMode": "As Played", "arpRate": "1/16", "arpVelocity": "Accent 3", "arpGate": 45.0,
        "swing": 15.0, "density": 55.0, "tension": 40.0, "phraseBars": 4, "seed": 2112,
    }),
    ("Lydian Dream", "Fmaj7#11:8 Em7:8 Dmaj7#11:8 Cmaj7:8", {
        "bpm": 92.0, "voiceCount": 5, "arpMode": "Voice Path", "arpRate": "1/8", "arpGate": 90.0,
        "pathSpan": 0.75, "pathRate": "1/8", "tension": 80.0, "density": 30.0, "rest": 45.0, "synthTone": 45.0,
        "seed": 1111,
    }),
    ("Funk Sixteenths", "E7:8 A7:8 E7 B7sus4 B7 E7:8", {
        "bpm": 104.0, "swing": 20.0, "arpRate": "1/16", "arpGate": 25.0, "arpOctaves": 1,
        "arpVelocity": "Accent 4", "arpMode": "Up Down", "improvRate": "1/16", "density": 65.0,
        "chromatic": 35.0, "tension": 30.0, "synthTone": 85.0, "seed": 1970,
    }),
    ("Lo-Fi Study", "Ebmaj7 Dm7 Gm7 Cm7 F7", {
        "bpm": 78.0, "swing": 62.0, "arpRate": "1/8", "arpGate": 60.0, "arpVelocity": "Human",
        "improvRate": "1/8", "density": 30.0, "rest": 40.0, "tension": 55.0, "synthTone": 25.0, "seed": 404,
    }),
    ("Chorale Eight Voices", "C F/C G7/B C Am Dm7 G7sus4 G7 C:8", {
        "bpm": 72.0, "voiceCount": 8, "lowNote": 36, "highNote": 84, "arpOn": False, "improvOn": False,
        "pathSpan": 0.5, "pathRate": "1/8",
        **voice_styles("Approach", "Scale Walk", "Suspension", "Approach", "Scale Walk", "Suspension",
                       "Enclosure", "Approach"),
    }),
    ("Live Chord Arpeggiator", "Dm7 G7 Cmaj7 A7b9", {
        "chordSource": "Live MIDI", "liveQuantize": "1/4", "arpMode": "Up Down", "arpRate": "1/16",
        "arpOctaves": 2, "arpGate": 60.0, "voicesOn": False, "improvOn": False, "seed": 1,
    }),
    ("Live Jam Companion", "Dm7 G7 Cmaj7 A7b9", {
        "chordSource": "Live MIDI", "liveQuantize": "1 Bar", "arpOn": False, "density": 50.0, "tension": 55.0,
        "chromatic": 25.0, "improvRate": "1/8", "seed": 5150,
    }),
]


def validate(name, values):
    for key, value in values.items():
        if key not in DEFAULTS:
            sys.exit(f"{name}: unknown parameter {key}")
        if key in CHOICES and value not in CHOICES[key]:
            sys.exit(f"{name}: {value} is not a choice of {key}")
        if key in RANGES and not RANGES[key][0] <= value <= RANGES[key][1]:
            sys.exit(f"{name}: {key} {value} is out of range")
        if key in SWITCHES and not isinstance(value, bool):
            sys.exit(f"{name}: {key} must be on or off")
    if values["highNote"] - values["lowNote"] < MINIMUM_RANGE_WIDTH:
        sys.exit(f"{name}: the voice range is narrower than two octaves")
    if values["improvHigh"] - values["improvLow"] < MINIMUM_RANGE_WIDTH:
        sys.exit(f"{name}: the improvisation range is narrower than two octaves")


def stored_value(key, value):
    if key in CHOICES:
        return float(CHOICES[key].index(value))
    if key in SWITCHES:
        return 1.0 if value else 0.0
    return float(value)


def preset_xml(progression, values):
    parameters = "\n".join(
        f"    <PARAM id={quoteattr(key)} value=\"{stored_value(key, value):g}\"/>" for key, value in values.items())
    return (
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n"
        f"<ArpeVSTProState schema=\"{SCHEMA_VERSION}\">\n"
        "  <Parameters>\n"
        f"{parameters}\n"
        "  </Parameters>\n"
        f"  <Progression text={quoteattr(progression)}/>\n"
        "</ArpeVSTProState>\n"
    )


def main():
    OUTPUT_FOLDER.mkdir(exist_ok=True)
    for stale in OUTPUT_FOLDER.glob("*" + PRESET_EXTENSION):
        stale.unlink()
    for name, progression, overrides in PRESETS:
        values = {**DEFAULTS, **overrides}
        validate(name, values)
        (OUTPUT_FOLDER / (name + PRESET_EXTENSION)).write_text(preset_xml(progression, values), encoding="utf-8")
    print(f"{len(PRESETS)} presets written to {OUTPUT_FOLDER}")


if __name__ == "__main__":
    main()
