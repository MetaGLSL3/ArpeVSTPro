import itertools
import json
import pathlib
import sys
from xml.sax.saxutils import quoteattr

OUTPUT_FOLDER = pathlib.Path(__file__).resolve().parent.parent / "Presets"
PRESET_EXTENSION = ".arpepreset"
SCHEMA_VERSION = "2"
VOICE_COUNT_MAXIMUM = 8
MINIMUM_RANGE_WIDTH = 24

PARAMETER_TABLE = pathlib.Path(__file__).resolve().parent / "parameter_table.json"
MINIMUM_PRESET_COUNT = 60
MINIMUM_PER_CATEGORY = 5


def load_table():
    return json.loads(PARAMETER_TABLE.read_text(encoding="utf-8"))["parameters"]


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


LEGACY_PRESETS = [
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


LEGACY_UPGRADES = {
    "Jazz ii-V-I": ("Bebop", "Electric Piano", "Vibraphone", "Mellow Lead"),
    "Minor Blues": ("Blues", "Drawbar Organ", "Electric Piano", "Mellow Lead"),
    "Bossa Evening": ("Latin", "Nylon Pluck", "Marimba", "Breath Flute"),
    "Pop Anthem": ("Pop", "Felt Keys", "Glass Bells", "Saw Lead"),
    "Neo Soul Haze": ("Lo-Fi", "Electric Piano", "Felt Keys", "Mellow Lead"),
    "Cinematic Rise": ("Cinematic", "String Ensemble", "Glass Bells", "Brass Section"),
    "Ambient Drift": ("Ambient", "Warm Pad", "Glass Bells", "Breath Flute"),
    "Trance Gate": ("Pop", "Warm Pad", "Saw Lead", "Saw Lead"),
    "Ratchet Machine": ("Funk", "Warm Pad", "Saw Lead", "Mellow Lead"),
    "Baroque Sequence": ("Classical", "String Ensemble", "Nylon Pluck", "Breath Flute"),
    "Gospel Turnaround": ("Blues", "Drawbar Organ", "Electric Piano", "Mellow Lead"),
    "Dark Minor": ("Cinematic", "String Ensemble", "Marimba", "Brass Section"),
    "Three Tonic Cycles": ("Bebop", "Electric Piano", "Vibraphone", "Mellow Lead"),
    "Dorian Groove": ("Modal", "Electric Piano", "Marimba", "Mellow Lead"),
    "Lydian Dream": ("Ambient", "Warm Pad", "Glass Bells", "Breath Flute"),
    "Funk Sixteenths": ("Funk", "Electric Piano", "Nylon Pluck", "Saw Lead"),
    "Lo-Fi Study": ("Lo-Fi", "Felt Keys", "Electric Piano", "Mellow Lead"),
    "Chorale Eight Voices": ("Classical", "String Ensemble", "Glass Bells", "Breath Flute"),
    "Live Chord Arpeggiator": ("Pop", "Warm Pad", "Electric Piano", "Mellow Lead"),
    "Live Jam Companion": ("Bebop", "Electric Piano", "Vibraphone", "Mellow Lead"),
}


def upgraded(name, overrides):
    style, voices, arp, lead = LEGACY_UPGRADES[name]
    return {**overrides, "improvStyle": style, "voicesInstrument": voices, "arpInstrument": arp,
            "improvInstrument": lead}


def improviser(style, interaction="Off", **settings):
    return {"improvOn": True, "improvStyle": style, "improvInteraction": interaction, **settings}


def bass(style, instrument="Upright Bass", **settings):
    return {"bassOn": True, "bassStyle": style, "bassInstrument": instrument, **settings}


def comp(pattern, voicing, instrument="Electric Piano", **settings):
    return {"compOn": True, "compPattern": pattern, "compVoicing": voicing, "compInstrument": instrument, **settings}


def drums(groove, **settings):
    return {"drumsOn": True, "drumGroove": groove, **settings}


def sound(voices, arp, lead):
    return {"voicesInstrument": voices, "arpInstrument": arp, "improvInstrument": lead}


MAJOR_CYCLE = "Dm7 G7 Cmaj7:8 Cm7 F7 Bbmaj7:8 Bbm7 Eb7 Abmaj7:8 Am7 D7 Gmaj7:8"
MINOR_CYCLE = "Dm7b5 G7b9 Cm6:8 Gm7b5 C7b9 Fm6:8 Cm7b5 F7b9 Bbm6:8 Am7b5 D7b9 Gm6:8"
TWELVE_BAR = "F7 Bb7 F7 F7 Bb7 Bb7 F7 D7 Gm7 C7 F7 C7"
MINOR_BLUES = "Cm7 Cm7 Cm7 Cm7 Fm7 Fm7 Cm7 Cm7 Ab7 G7 Cm7 G7"
RHYTHM_CYCLE = ("Bbmaj7:2 G7:2 Cm7:2 F7:2 Dm7:2 G7:2 Cm7:2 F7:2 Fm7:2 Bb7:2 Ebmaj7:2 Ab7:2 Dm7:2 G7:2 Cm7:2 F7:2")
MODAL_VAMP = "Dm7:16 Ebmaj7:8 Dm7:8"
POP_LOOP = "C G Am F"
BALLAD = "Ebmaj7 C7 Fm7 Bb7 Gm7 C7 Fm7 Bb7 Ebmaj7 Eb7 Abmaj7 Db7 Gm7 C7 Fm7 Bb7"
BOSSA = "Fmaj7:8 G7:8 Gm7 C7 Fmaj7:8 Bbmaj7:8 Eb7:8 Am7 D7 Gm7 C7"
GOSPEL = "C E7 Am C7 F Fdim7 C/G A7 Dm7 G7 C:8"
CINEMATIC = "Dm Bb F C Fm Db Ab Eb Abm E B F#"

NEW_PRESETS = [
    ("Walking Trio", MAJOR_CYCLE, "Jazz", ("trio", "walking", "swing"),
     "Swing trio with a walking bass and rootless comping", {
         "bpm": 168.0, "swing": 60.0, "arpOn": False, **improviser("Bebop"), **bass("Walking"),
         **comp("Swing Comp", "Rootless A"), **drums("Swing"), **sound("Electric Piano", "Vibraphone", "Vibraphone"),
         "seed": 3101}),
    ("Ballad Brushes", BALLAD, "Jazz", ("ballad", "brushes", "trio"),
     "Slow ballad with brushes, a two-feel bass and a breathy lead", {
         "bpm": 66.0, "swing": 45.0, "arpOn": False, **improviser("Ballad", improvRate="1/8T"),
         **bass("Two-Feel"), **comp("Sustained", "Drop 2", "Felt Keys"), **drums("Jazz Brushes"),
         **sound("Felt Keys", "Vibraphone", "Breath Flute"), "seed": 3102}),
    ("Rhythm Cycle Bebop", RHYTHM_CYCLE, "Jazz", ("bebop", "fast", "duo"),
     "Fast bebop lines over a rhythm-changes cycle with bass and drums", {
         "bpm": 208.0, "swing": 55.0, "arpOn": False, "voicesOn": False,
         **improviser("Bebop", improvRate="1/8", density=70.0, chromatic=45.0), **bass("Walking"), **drums("Swing"),
         **sound("Electric Piano", "Vibraphone", "Mellow Lead"), "seed": 3103}),
    ("Call and Response Swing", "Dm7 G7 Cmaj7 A7b9", "Jazz", ("call and response", "swing", "interactive"),
     "Play a phrase and the improviser answers in the same rhythm", {
         "bpm": 140.0, "swing": 58.0, "arpOn": False, **improviser("Bebop", "Call & Response"),
         **bass("Walking"), **comp("Charleston", "Rootless B"), **drums("Swing"),
         **sound("Electric Piano", "Vibraphone", "Mellow Lead"), "seed": 3104}),
    ("Modal Quartal", MODAL_VAMP, "Jazz", ("modal", "quartal", "listen"),
     "Quartal voicings over a modal vamp; the improviser listens and leaves space", {
         "bpm": 132.0, "arpOn": False, **improviser("Modal", "Listen", tension=55.0), **bass("Two-Feel"),
         **comp("Sustained", "Quartal"), **sound("Electric Piano", "Vibraphone", "Mellow Lead"), "seed": 3105}),
    ("Seven Eight Modal", "Em7:7 F#m7:7 Gmaj7:7 F#m7:7", "Jazz", ("odd meter", "modal", "7/8"),
     "Modal quartet in seven-eight time", {
         "bpm": 150.0, "meter": "7/8", "arpOn": False, **improviser("Modal"), **bass("Root Eighths"),
         **comp("Stabs", "Quartal"), **drums("Funk"), **sound("Electric Piano", "Marimba", "Mellow Lead"),
         "seed": 3106}),
    ("Twelve Bar Shuffle", TWELVE_BAR, "Blues", ("shuffle", "twelve bar", "organ"),
     "Shuffle blues band with organ comping and a walking bass", {
         "bpm": 120.0, "swing": 66.0, "arpOn": False, **improviser("Blues"), **bass("Walking"),
         **comp("Charleston", "Shell", "Drawbar Organ"), **drums("Shuffle"),
         **sound("Drawbar Organ", "Electric Piano", "Mellow Lead"), "seed": 3201}),
    ("Slow Minor Blues Band", MINOR_BLUES, "Blues", ("minor", "slow", "12/8"),
     "Slow minor blues in twelve-eight with a full band", {
         "bpm": 60.0, "meter": "12/8", "arpOn": False, **improviser("Blues", improvRate="1/8T"),
         **bass("Two-Feel"), **comp("Sustained", "Close", "Electric Piano"), **drums("Ballad"),
         **sound("Electric Piano", "Felt Keys", "Mellow Lead"), "seed": 3202}),
    ("Blues Trade Twos", TWELVE_BAR, "Blues", ("trade", "interactive", "twelve bar"),
     "Trade two-bar solos with the improviser over bass and drums", {
         "bpm": 126.0, "swing": 60.0, "arpOn": False, **improviser("Blues", "Trade", tradeBars="2"),
         **bass("Walking"), **drums("Shuffle"), **sound("Electric Piano", "Vibraphone", "Mellow Lead"),
         "seed": 3203}),
    ("Gospel Organ Harmony", GOSPEL, "Blues", ("gospel", "harmony", "organ"),
     "Organ comping; the improviser harmonises every note you play", {
         "bpm": 80.0, "swing": 40.0, "arpOn": False, "voicesOn": False,
         **improviser("Blues", "Harmony", harmonyInterval="Sixth"), **comp("Sustained", "Close", "Drawbar Organ"),
         **sound("Drawbar Organ", "Electric Piano", "Mellow Lead"), "seed": 3204}),
    ("Rock Blues", "A7 D7 A7 A7 D7 D7 A7 A7 E7 D7 A7 E7", "Blues", ("rock", "twelve bar", "driving"),
     "Driving rock blues with root eighths and a saw lead", {
         "bpm": 138.0, "arpOn": False, **improviser("Rock"), **bass("Root Eighths", "Synth Bass"),
         **comp("Stabs", "Triad", "Drawbar Organ"), **drums("Rock"), **sound("Drawbar Organ", "Saw Lead", "Saw Lead"),
         "seed": 3205}),
    ("Bossa Trio", BOSSA, "Latin", ("bossa", "trio", "nylon"),
     "Bossa nova trio with nylon guitar comping", {
         "bpm": 136.0, "arpOn": False, **improviser("Latin"), **bass("Bossa"), **comp("Bossa", "Drop 2", "Nylon Pluck"),
         **drums("Bossa"), **sound("Nylon Pluck", "Marimba", "Breath Flute"), "seed": 3301}),
    ("Samba Fire", "Am7 D7 Gmaj7 Cmaj7 F#m7b5 B7 Em7:8", "Latin", ("samba", "fast", "duo"),
     "Fast samba groove with a tumbao bass and a flute lead", {
         "bpm": 104.0, "arpOn": False, **improviser("Latin", improvRate="1/16"), **bass("Tumbao"), **drums("Samba"),
         **sound("Nylon Pluck", "Marimba", "Breath Flute"), "seed": 3302}),
    ("Salsa Montuno", "Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7 Gm7:8", "Latin", ("salsa", "tumbao", "montuno"),
     "Tumbao bass under piano stabs, no drums", {
         "bpm": 112.0, **improviser("Latin"), **bass("Tumbao"), **comp("Stabs", "Close", "Electric Piano"),
         "arpMode": "Up Down", "arpRate": "1/8", **sound("Electric Piano", "Marimba", "Brass Section"),
         "seed": 3303}),
    ("Latin Harmony Duet", "Dm7 G7 Cmaj7 Fmaj7 Bm7b5 E7 Am7:8", "Latin", ("harmony", "duet", "interactive"),
     "The improviser plays a third below your melody over bossa comping", {
         "bpm": 120.0, "arpOn": False, **improviser("Latin", "Harmony"), **comp("Bossa", "Shell", "Nylon Pluck"),
         **drums("Bossa"), **sound("Nylon Pluck", "Marimba", "Breath Flute"), "seed": 3304}),
    ("Bossa Call", "Fmaj7 Gm7 C7 Fmaj7", "Latin", ("call and response", "bossa", "bass"),
     "A bossa bass line and an improviser that answers your calls", {
         "bpm": 128.0, "arpOn": False, **improviser("Latin", "Call & Response"), **bass("Bossa"),
         **sound("Nylon Pluck", "Marimba", "Breath Flute"), "seed": 3305}),
    ("Pop Band Eighths", POP_LOOP, "Pop", ("band", "eighths", "four chords"),
     "Four-chord pop band with driving eighths", {
         "bpm": 116.0, **improviser("Pop"), **bass("Root Eighths", "Synth Bass"),
         **comp("Pop Eighths", "Triad", "Felt Keys"), **drums("Pop"), **sound("Felt Keys", "Glass Bells", "Saw Lead"),
         "seed": 3401}),
    ("Rock Drive", "Em C G D", "Pop", ("rock", "driving", "anthem"),
     "Rock band with power stabs and a saw lead", {
         "bpm": 132.0, "arpOn": False, **improviser("Rock"), **bass("Root Eighths", "Synth Bass"),
         **comp("Stabs", "Triad", "Saw Lead"), **drums("Rock"), **sound("Warm Pad", "Saw Lead", "Saw Lead"),
         "seed": 3402}),
    ("Funk Machine", "E7:8 A7:8 E7 B7sus4 B7 E7:8", "Pop", ("funk", "sixteenths", "band"),
     "Tight funk band with a slap-style bass and short stabs", {
         "bpm": 100.0, "swing": 15.0, "arpOn": False, **improviser("Funk", improvRate="1/16"),
         **bass("Funk", "Synth Bass"), **comp("Stabs", "Shell", "Electric Piano"), **drums("Funk"),
         **sound("Electric Piano", "Nylon Pluck", "Saw Lead"), "seed": 3403}),
    ("Offbeat Skank", "Am D G Em", "Pop", ("reggae", "offbeat", "half-time"),
     "Offbeat chord skank over a half-time beat", {
         "bpm": 84.0, "arpOn": False, **improviser("Pop"), **comp("Offbeat Skank", "Triad", "Drawbar Organ"),
         **drums("Half-Time"), **sound("Drawbar Organ", "Electric Piano", "Mellow Lead"), "seed": 3404}),
    ("Pop Listen Along", "F C Dm Bb", "Pop", ("listen", "interactive", "sing along"),
     "Play the melody; the improviser fills the gaps you leave", {
         "bpm": 104.0, "arpOn": False, **improviser("Pop", "Listen"), **comp("Pop Eighths", "Close", "Felt Keys"),
         **drums("Pop"), **sound("Felt Keys", "Glass Bells", "Mellow Lead"), "seed": 3405}),
    ("Lo-Fi Beat Tape", "Ebmaj7 Dm7 Gm7 Cm7 F7", "Electronic", ("lo-fi", "beat", "chill"),
     "Dusty lo-fi beat with felt keys and a soft synth bass", {
         "bpm": 76.0, "swing": 58.0, "arpOn": False, **improviser("Lo-Fi"), **bass("Pedal", "Synth Bass"),
         **comp("Sustained", "Rootless B", "Felt Keys"), **drums("Lo-Fi"),
         **sound("Felt Keys", "Electric Piano", "Mellow Lead"), "seed": 3501}),
    ("Synth Pulse", "Am F C G", "Electronic", ("synth", "pulse", "arpeggio"),
     "Synth bass and a steady pulse under a gated arpeggio", {
         "bpm": 124.0, "arpRate": "1/16", "arpGate": 35.0, "arpOctaves": 2, **improviser("Pop"),
         **bass("Root Eighths", "Synth Bass"), **drums("Ambient Pulse"), **sound("Warm Pad", "Saw Lead", "Saw Lead"),
         "seed": 3502}),
    ("Half-Time Drop", "Fm Db Ab Eb", "Electronic", ("half-time", "sub bass", "dark"),
     "Half-time beat with a sub bass and a funky lead", {
         "bpm": 140.0, "arpOn": False, **improviser("Funk"), **bass("Funk", "Sub Bass"), **drums("Half-Time"),
         **sound("Warm Pad", "Saw Lead", "Saw Lead"), "seed": 3503}),
    ("Synth Trade", "Cm Ab Eb Bb", "Electronic", ("trade", "interactive", "synth"),
     "Trade two-bar synth solos over a pop beat", {
         "bpm": 120.0, "arpOn": False, **improviser("Rock", "Trade", tradeBars="2"), **drums("Pop"),
         **sound("Warm Pad", "Saw Lead", "Saw Lead"), "seed": 3504}),
    ("Lo-Fi Call", "Fmaj7 Em7 Dm7 Cmaj7", "Electronic", ("call and response", "lo-fi", "keys"),
     "Lo-fi keys and bass; the improviser answers your phrases", {
         "bpm": 82.0, "swing": 55.0, "arpOn": False, **improviser("Lo-Fi", "Call & Response"),
         **bass("Pedal", "Synth Bass"), **comp("Sustained", "Rootless A", "Felt Keys"),
         **sound("Felt Keys", "Electric Piano", "Mellow Lead"), "seed": 3505}),
    ("Modulating Score", CINEMATIC, "Cinematic", ("score", "modulation", "strings"),
     "Strings and a pulse through modulating keys with a brass lead", {
         "bpm": 96.0, "arpOn": False, **improviser("Cinematic"), **comp("Sustained", "Drop 2", "String Ensemble"),
         **drums("Ambient Pulse"), **sound("String Ensemble", "Glass Bells", "Brass Section"), "seed": 3601}),
    ("Epic Strings", "Dm Bb F C", "Cinematic", ("epic", "strings", "pedal"),
     "Arpeggiated strings over a pedal sub bass", {
         "bpm": 88.0, "arpOn": False, **improviser("Cinematic"), **bass("Pedal", "Sub Bass"),
         **comp("Arpeggiated Pad", "Close", "String Ensemble"), **sound("String Ensemble", "Glass Bells", "Brass Section"),
         "seed": 3602}),
    ("Tension Rising", "Cm Abmaj7 Fm7 G7b9", "Cinematic", ("build", "tension", "drums"),
     "The improviser builds intensity over sixteen bars of half-time drums", {
         "bpm": 92.0, **improviser("Cinematic", improvBuild=True, improvBuildBars=16), **drums("Half-Time"),
         **sound("String Ensemble", "Marimba", "Brass Section"), "seed": 3603}),
    ("Six Eight Saga", "Em C G D Em C D B7", "Cinematic", ("6/8", "saga", "band"),
     "A sweeping six-eight theme with the whole band", {
         "bpm": 84.0, "meter": "6/8", "arpOn": False, **improviser("Cinematic"), **bass("Two-Feel", "Upright Bass"),
         **comp("Arpeggiated Pad", "Drop 2", "String Ensemble"), **drums("Ballad"),
         **sound("String Ensemble", "Glass Bells", "Brass Section"), "seed": 3604}),
    ("Glass Garden", "Cmaj7:8 Fmaj7#11:8 Am7:8 Gsus2:8", "Ambient", ("bells", "pad", "calm"),
     "Glass bells drifting over a warm pad", {
         "bpm": 72.0, "arpOn": False, **improviser("Ambient", rest=55.0), **comp("Sustained", "Quartal", "Warm Pad"),
         **sound("Warm Pad", "Glass Bells", "Glass Bells"), "seed": 3701}),
    ("Floating Pulse", "Dmaj7:8 Bm7:8 Gmaj7:8 A6:8", "Ambient", ("pulse", "floating", "slow"),
     "A soft ambient pulse under slow voices", {
         "bpm": 80.0, **improviser("Ambient"), **drums("Ambient Pulse"), **sound("Warm Pad", "Glass Bells", "Breath Flute"),
         "seed": 3702}),
    ("Ambient Listener", "Ebmaj7:8 Cm7:8 Abmaj7:8 Bbsus4:8", "Ambient", ("listen", "interactive", "space"),
     "Play freely; the improviser answers from a distance", {
         "bpm": 70.0, **improviser("Ambient", "Listen"), **sound("Warm Pad", "Glass Bells", "Breath Flute"),
         "seed": 3703}),
    ("Ballad Nocturne", "Am7 Dm7 G7 Cmaj7 Fmaj7 Bm7b5 E7 Am7", "Ambient", ("ballad", "night", "keys"),
     "A quiet nocturne on felt keys", {
         "bpm": 64.0, "arpOn": False, **improviser("Ballad"), **comp("Sustained", "Drop 2", "Felt Keys"),
         **sound("Felt Keys", "Glass Bells", "Breath Flute"), "seed": 3704}),
    ("Classical Waltz", "C G7 C F C G7 C C", "Classical", ("waltz", "3/4", "strings"),
     "A light waltz in three-four with bass and string chords", {
         "bpm": 132.0, "meter": "3/4", "arpOn": False, **improviser("Classical"), **bass("Two-Feel", "Upright Bass"),
         **comp("Stabs", "Triad", "String Ensemble"), **sound("String Ensemble", "Nylon Pluck", "Breath Flute"),
         "seed": 3801}),
    ("Ground Bass", "D A Bm F#m G D G A", "Classical", ("ground bass", "baroque", "variations"),
     "Variations over a repeating ground bass", {
         "bpm": 84.0, **improviser("Classical"), **bass("Walking", "Upright Bass"),
         **sound("String Ensemble", "Nylon Pluck", "Breath Flute"), "seed": 3802}),
    ("Chamber Harmony", "F C/E Dm Am Bb F/A Gm C", "Classical", ("harmony", "chamber", "interactive"),
     "Chamber voices; the improviser doubles your line a sixth below", {
         "bpm": 76.0, "arpOn": False, **improviser("Classical", "Harmony", harmonyInterval="Sixth"),
         **sound("String Ensemble", "Nylon Pluck", "Breath Flute"), "seed": 3803}),
    ("Five Four Etude", "Am Em F G Am:10", "Classical", ("5/4", "etude", "odd meter"),
     "An etude in five-four for voices, arpeggio and improviser", {
         "bpm": 108.0, "meter": "5/4", "arpMode": "Up Down", **improviser("Classical"),
         **sound("String Ensemble", "Marimba", "Breath Flute"), "seed": 3804}),
    ("Baroque Trio", "C G/B Am Em/G F C/E Dm G", "Classical", ("baroque", "trio", "counterpoint"),
     "Walking continuo bass and keyboard chords under a flute line", {
         "bpm": 96.0, "arpOn": False, **improviser("Classical"), **bass("Walking", "Upright Bass"),
         **comp("Stabs", "Close", "Nylon Pluck"), **sound("String Ensemble", "Nylon Pluck", "Breath Flute"),
         "seed": 3805}),
    ("Live Trio Backing", "Dm7 G7 Cmaj7 A7b9", "Live", ("live input", "trio", "backing"),
     "Bass, comping and drums follow the chords you play", {
         "chordSource": "Live MIDI", "liveQuantize": "1/2", "arpOn": False, "voicesOn": False,
         "improvStyle": "Bebop", **bass("Walking"), **comp("Swing Comp", "Rootless A"), **drums("Swing"),
         "seed": 3901}),
    ("Live Trade Session", "Dm7 G7 Cmaj7 A7b9", "Live", ("live input", "trade", "interactive"),
     "Trade four-bar solos over the chords you play", {
         "chordSource": "Live MIDI", "liveQuantize": "1 Bar", "arpOn": False,
         **improviser("Bebop", "Trade", tradeBars="4", leadInputChannel="2"), **drums("Swing"), "seed": 3902}),
    ("Live Harmony Partner", "Dm7 G7 Cmaj7 A7b9", "Live", ("live input", "harmony", "split"),
     "Chords below the split, melody above: the improviser harmonises it", {
         "chordSource": "Live MIDI", "liveQuantize": "1/4", "arpOn": False, "voicesOn": False,
         **improviser("Pop", "Harmony", splitNote=60), **sound("Electric Piano", "Electric Piano", "Mellow Lead"),
         "seed": 3903}),
]


def all_presets():
    presets = []
    for name, progression, overrides in LEGACY_PRESETS:
        category, tags, description = METADATA[name]
        presets.append((name, progression, category, tags, description, upgraded(name, overrides)))
    return presets + NEW_PRESETS


def coverage_problems(presets):
    resolved = [(category, {**DEFAULTS, **values}) for _, _, category, _, _, values in presets]
    problems = []
    if len(presets) < MINIMUM_PRESET_COUNT:
        problems.append(f"only {len(presets)} presets")
    for category in CATEGORIES:
        if sum(1 for preset_category, _ in resolved if preset_category == category) < MINIMUM_PER_CATEGORY:
            problems.append(f"fewer than {MINIMUM_PER_CATEGORY} presets in {category}")
    improvising = [values for _, values in resolved if values["improvOn"]]
    for style in set(CHOICES["improvStyle"]) - {values["improvStyle"] for values in improvising}:
        problems.append(f"no improvising preset uses the {style} style")
    for mode in set(CHOICES["improvInteraction"]) - {values["improvInteraction"] for values in improvising}:
        problems.append(f"no improvising preset uses the {mode} interaction")
    combinations = {(values["bassOn"], values["compOn"], values["drumsOn"]) for _, values in resolved}
    for combination in itertools.product((False, True), repeat=3):
        if combination not in combinations:
            problems.append(f"no preset uses the band combination {combination}")
    return problems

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


def preset_xml(name, progression, category, tags, description, values):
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
    presets = all_presets()
    names = [preset[0] for preset in presets]
    if len(set(names)) != len(names):
        sys.exit("preset names must be unique")
    problems = coverage_problems(presets)
    if problems:
        sys.exit("; ".join(problems))
    OUTPUT_FOLDER.mkdir(exist_ok=True)
    for stale in OUTPUT_FOLDER.glob("*" + PRESET_EXTENSION):
        stale.unlink()
    for name, progression, category, tags, description, overrides in presets:
        values = {**DEFAULTS, **overrides}
        validate(name, values)
        document = preset_xml(name, progression, category, tags, description, values)
        (OUTPUT_FOLDER / (name + PRESET_EXTENSION)).write_text(document, encoding="utf-8")
    print(f"{len(presets)} presets written to {OUTPUT_FOLDER}")

if __name__ == "__main__":
    main()
