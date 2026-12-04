import json
import pathlib
import sys
from xml.sax.saxutils import quoteattr

OUTPUT_FOLDER = pathlib.Path(__file__).resolve().parent.parent / "Presets"
PRESET_EXTENSION = ".arpepreset"
SCHEMA_VERSION = "1"
VOICE_COUNT_MAXIMUM = 8
MINIMUM_RANGE_WIDTH = 24

PARAMETER_TABLE = pathlib.Path(__file__).resolve().parent / "parameter_table.json"
FIRST_VERSION = 1


def load_table():
    entries = json.loads(PARAMETER_TABLE.read_text(encoding="utf-8"))["parameters"]
    return [entry for entry in entries if entry["version"] == FIRST_VERSION]


def default_value(entry):
    if entry["kind"] == "choice":
        return entry["choices"][int(entry["default"])]
    if entry["kind"] == "toggle":
        return bool(entry["default"])
    if entry["kind"] == "integer":
        return int(entry["default"])
    return float(entry["default"])


TABLE = load_table()
CHOICES = {entry["id"]: entry["choices"] for entry in TABLE if entry["kind"] == "choice"}
RANGES = {entry["id"]: (entry["minimum"], entry["maximum"]) for entry in TABLE if entry["kind"] in ("integer", "number")}
SWITCHES = {entry["id"] for entry in TABLE if entry["kind"] == "toggle"}
DEFAULTS = {entry["id"]: default_value(entry) for entry in TABLE if not entry["id"].endswith("Style")}
DEFAULTS.update({entry["id"]: default_value(entry) for entry in TABLE if entry["id"].endswith("Style")})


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
        "arpVelocity": "Accent 4", "synthTone": 80.0, "seed": 138,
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
        "bpm": 72.0, "voiceCount": 8, "lowNote": 36, "highNote": 84, "arpOn": False,
        "pathSpan": 0.5, "pathRate": "1/8",
        **voice_styles("Approach", "Scale Walk", "Suspension", "Approach", "Scale Walk", "Suspension",
                       "Enclosure", "Approach"),
    }),
    ("Live Chord Arpeggiator", "Dm7 G7 Cmaj7 A7b9", {
        "chordSource": "Live MIDI", "liveQuantize": "1/4", "arpMode": "Up Down", "arpRate": "1/16",
        "arpOctaves": 2, "arpGate": 60.0, "voicesOn": False, "seed": 1,
    }),
    ("Live Jam Companion", "Dm7 G7 Cmaj7 A7b9", {
        "chordSource": "Live MIDI", "liveQuantize": "1 Bar", "arpOn": False, "density": 50.0, "tension": 55.0,
        "chromatic": 25.0, "improvRate": "1/8", "seed": 5150,
    }),
]


AUTHOR = "MetaGLSL"
CATEGORIES = ("Jazz", "Blues", "Latin", "Pop", "Electronic", "Cinematic", "Ambient", "Classical", "Live")

METADATA = {
    "Jazz ii-V-I": ("Jazz", ("swing", "ii-V-I", "bebop"), "Swinging ii-V-I changes with a triplet improviser"),
    "Minor Blues": ("Blues", ("blues", "minor", "triplets"), "Slow minor blues over a pedal arpeggio"),
    "Bossa Evening": ("Latin", ("bossa", "smooth"), "Gentle bossa changes with accented sixteenths"),
    "Pop Anthem": ("Pop", ("anthem", "four chords"), "Bright four-chord loop with a rising arpeggio"),
    "Neo Soul Haze": ("Jazz", ("soul", "laid back", "extended"), "Laid-back extended chords with a human feel"),
    "Cinematic Rise": ("Cinematic", ("epic", "build"), "Wide voicings that open up over a ramping arpeggio"),
    "Ambient Drift": ("Ambient", ("pad", "slow", "evolving"), "Slow evolving voices with sparse random notes"),
    "Trance Gate": ("Electronic", ("trance", "gate", "sixteenths"), "Gated sixteenth arpeggio across three octaves"),
    "Ratchet Machine": ("Electronic", ("ratchet", "pedal", "sequencer"), "Ratcheted pedal sequence with accents"),
    "Baroque Sequence": ("Classical", ("baroque", "counterpoint"), "Descending sixteenths over a baroque bass line"),
    "Gospel Turnaround": ("Blues", ("gospel", "turnaround", "church"), "Gospel passing chords with a triplet feel"),
    "Dark Minor": ("Cinematic", ("dark", "minor", "tension"), "Tense minor harmony with approach-note voices"),
    "Three Tonic Cycles": ("Jazz", ("coltrane", "fast", "modulation"), "Fast three-tonic cycles for practice"),
    "Dorian Groove": ("Pop", ("groove", "dorian", "vamp"), "Two-chord Dorian vamp with an as-played arpeggio"),
    "Lydian Dream": ("Ambient", ("lydian", "dreamy", "voice path"), "Dreamy Lydian chords following the voice paths"),
    "Funk Sixteenths": ("Pop", ("funk", "sixteenths", "dominant"), "Tight dominant funk with short sixteenths"),
    "Lo-Fi Study": ("Electronic", ("lo-fi", "chill", "swing"), "Dusty swung chords for a relaxed study session"),
    "Chorale Eight Voices": ("Classical", ("chorale", "eight voices", "voice leading"), "Eight-voice chorale with careful voice leading"),
    "Live Chord Arpeggiator": ("Live", ("live input", "arpeggiator"), "Arpeggiates the chords you play"),
    "Live Jam Companion": ("Live", ("live input", "improviser"), "Improvises over the chords you play"),
}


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


def preset_xml(name, progression, values):
    category, tags, description = METADATA[name]
    if category not in CATEGORIES:
        sys.exit(f"{name}: unknown category {category}")
    attributes = (f" category={quoteattr(category)} tags={quoteattr(','.join(tags))}"
                  f" author={quoteattr(AUTHOR)} description={quoteattr(description)}")
    parameters = "\n".join(
        f"    <PARAM id={quoteattr(key)} value=\"{stored_value(key, value):g}\"/>" for key, value in values.items())
    return (
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n"
        f"<ArpeVSTProState schema=\"{SCHEMA_VERSION}\"{attributes}>\n"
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
        (OUTPUT_FOLDER / (name + PRESET_EXTENSION)).write_text(preset_xml(name, progression, values), encoding="utf-8")
    print(f"{len(PRESETS)} presets written to {OUTPUT_FOLDER}")


if __name__ == "__main__":
    main()
