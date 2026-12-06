import itertools
import json
import pathlib
import sys
import xml.etree.ElementTree as ET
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

PREMIUM_PRESETS = [
    ("Blue Note Afterglow", "Fm7 Bb7 Ebmaj7 Ab7 Dm7b5 G7b9 Cm7 F7", "Jazz",
     ("hard bop", "minor ii-v", "late night"),
     "Minor ii-v changes with brushed swing and a measured bebop solo", {
         "bpm": 148.0, "swing": 56.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Bebop", improvRate="1/8T", density=58.0, tension=72.0, chromatic=35.0),
         **bass("Walking"), **comp("Swing Comp", "Rootless B"), **drums("Jazz Brushes"),
         **sound("Electric Piano", "Vibraphone", "Mellow Lead"), "seed": 4101}),
    ("Cool Jazz Postcard", "Dbmaj7 Ebm7 Ab7 Dbmaj7 Gbmaj7 Fm7 Bb7 Ebm7 Ab7", "Jazz",
     ("cool jazz", "open harmony", "brushes"),
     "Open major harmonies, a relaxed two-feel bass and a soft flute lead", {
         "bpm": 108.0, "swing": 28.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Ballad", density=28.0, rest=38.0, tension=42.0),
         **bass("Two-Feel"), **comp("Sustained", "Rootless A"), **drums("Jazz Brushes"),
         **sound("Felt Keys", "Vibraphone", "Breath Flute"), "seed": 4102}),
    ("Jazz Waltz Nocturne", "Dm7 G7 Cmaj7 A7 Dm7 G7 Cmaj7", "Jazz",
     ("jazz waltz", "3/4", "night"),
     "A lyrical three-beat jazz waltz with brushed drums and warm piano", {
         "bpm": 126.0, "meter": "3/4", "swing": 48.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Ballad", improvRate="1/8T", density=32.0, rest=28.0),
         **bass("Two-Feel"), **comp("Swing Comp", "Drop 2"), **drums("Jazz Brushes"),
         **sound("Electric Piano", "Vibraphone", "Breath Flute"), "seed": 4103}),
    ("Bebop Quickstep", "Gm7 C7 Fmaj7 D7 Gm7 C7 Fmaj7 D7", "Jazz",
     ("bebop", "fast changes", "walking bass"),
     "Fast ii-v changes with a full walking trio and crisp bebop lines", {
         "bpm": 216.0, "swing": 58.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Bebop", improvRate="1/8", density=68.0, tension=58.0, chromatic=38.0),
         **bass("Walking"), **comp("Charleston", "Shell"), **drums("Swing"),
         **sound("Electric Piano", "Vibraphone", "Mellow Lead"), "seed": 4104}),
    ("Delta Moonlight", "Cm7 Cm7 Cm7 Cm7 Fm7 Fm7 Cm7 Cm7 Ab7 G7b9 Cm7 G7", "Blues",
     ("slow blues", "12/8", "minor"),
     "A slow minor 12/8 blues with two-feel bass and a smoky organ", {
         "bpm": 66.0, "meter": "12/8", "swing": 54.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Blues", improvRate="1/8T", density=36.0, rest=30.0, tension=48.0),
         **bass("Two-Feel"), **comp("Sustained", "Close", "Drawbar Organ"), **drums("Ballad"),
         **sound("Drawbar Organ", "Electric Piano", "Mellow Lead"), "seed": 4201}),
    ("Texas Shuffle Roadhouse", "A7 D7 A7 A7 D7 D7 A7 A7 E7 D7 A7 E7", "Blues",
     ("texas shuffle", "roadhouse", "driving"),
     "A hard-driving Texas shuffle with octave bass, bright organ and a gritty lead", {
         "bpm": 144.0, "swing": 68.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Rock", density=58.0, tension=56.0, chromatic=22.0),
         **bass("Root Eighths", "Synth Bass"), **comp("Stabs", "Triad", "Drawbar Organ"),
         **drums("Shuffle"), **sound("Drawbar Organ", "Nylon Pluck", "Saw Lead"), "seed": 4202}),
    ("Gospel Jubilee", GOSPEL, "Blues", ("gospel", "call and response", "brass"),
     "A jubilant gospel turnaround with organ stabs, brass and answering phrases", {
         "bpm": 104.0, "swing": 36.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Blues", "Call & Response", improvRate="1/8", density=52.0, tension=58.0),
         **bass("Walking"), **comp("Stabs", "Close", "Drawbar Organ"), **drums("Funk"),
         **sound("Drawbar Organ", "Electric Piano", "Brass Section"), "seed": 4203}),
    ("Afro-Cuban Clave", "Dm7 G7 Cmaj7 A7b9 Dm7 G7 Cmaj7 A7", "Latin",
     ("afro-cuban", "clave", "tumbao"),
     "A clave-minded Latin groove pairing tumbao bass with piano montuno stabs", {
         "bpm": 112.0, "swing": 8.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Latin", improvRate="1/16", density=48.0, tension=42.0),
         **bass("Tumbao"), **comp("Stabs", "Close"), **drums("Samba"),
         **sound("Electric Piano", "Nylon Pluck", "Brass Section"), "seed": 4301}),
    ("Choro in Bloom", "Am7 A7 Dm7 E7 Am7 D7 Gmaj7 E7", "Latin",
     ("choro", "2/4", "acoustic"),
     "A nimble two-beat choro with quick guitar figures, flute and light percussion", {
         "bpm": 144.0, "meter": "2/4", "swing": 18.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Latin", improvRate="1/16", density=54.0, rest=16.0),
         **bass("Bossa"), **comp("Bossa", "Drop 2", "Nylon Pluck"), **drums("Samba"),
         **sound("Nylon Pluck", "Marimba", "Breath Flute"), "seed": 4302}),
    ("Tango in Shadow", "Am E7 Am E7 Am Dm E7 Am", "Latin",
     ("tango", "2/4", "minor"),
     "A restrained minor tango with clipped string chords and a pulsing bass", {
         "bpm": 116.0, "meter": "2/4", "swing": 4.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Cinematic", improvRate="1/8", density=34.0, rest=30.0, tension=62.0),
         **bass("Two-Feel"), **comp("Stabs", "Close", "String Ensemble"),
         **sound("String Ensemble", "Nylon Pluck", "Mellow Lead"), "seed": 4303}),
    ("Andean Dawn", "Em D C B7", "Latin", ("andean folk", "6/8", "flute"),
     "A bright 6/8 folk theme with nylon plucks, a flute melody and a gentle pulse", {
         "bpm": 102.0, "meter": "6/8", "swing": 12.0, "arpOn": True, "arpMode": "Up",
         "arpRate": "1/8", "arpOctaves": 2, "arpGate": 58.0, "improvSafety": "Strict",
         **improviser("Latin", improvRate="1/8", density=34.0, rest=24.0),
         **bass("Two-Feel"), **sound("Nylon Pluck", "Marimba", "Breath Flute"), "seed": 4304}),
    ("Disco Stardust", "Fmaj7 Dm7 Bbmaj7 C7 Fmaj7 Dm7 Gm7 C7", "Pop",
     ("disco", "strings", "dance"),
     "Glossy disco colors, a buoyant bass line, string chords and a bright synth hook", {
         "bpm": 118.0, "swing": 6.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Pop", improvRate="1/8", density=42.0, tension=28.0, chromatic=8.0),
         **bass("Funk", "Synth Bass"), **comp("Pop Eighths", "Triad", "String Ensemble"),
         **drums("Pop"), **sound("String Ensemble", "Electric Piano", "Saw Lead"), "seed": 4401}),
    ("Ska Brass Parade", "Am D G Em Am D G Em", "Pop",
     ("ska", "offbeat", "brass"),
     "Up-tempo offbeat organ chops, buoyant bass and a punchy brass lead", {
         "bpm": 148.0, "swing": 10.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Pop", improvRate="1/8", density=42.0, rest=18.0),
         **bass("Root Eighths", "Synth Bass"), **comp("Offbeat Skank", "Triad", "Drawbar Organ"),
         **drums("Rock"), **sound("Drawbar Organ", "Nylon Pluck", "Brass Section"), "seed": 4402}),
    ("Reggaeton Afterdark", "Cm7 Abmaj7 Ebmaj7 Bb", "Pop",
     ("reggaeton", "half-time", "sub bass"),
     "A half-time dembow pulse with syncopated sub bass and clipped synth hooks", {
         "bpm": 94.0, "swing": 0.0, "arpOn": True, "arpMode": "Up Down", "arpRate": "1/8",
         "arpOctaves": 1, "arpGate": 38.0, "improvSafety": "Strict",
         **improviser("Pop", improvRate="1/8", density=32.0, rest=28.0),
         **bass("Pedal", "Sub Bass"), **comp("Stabs", "Triad"), **drums("Half-Time"),
         **sound("Warm Pad", "Saw Lead", "Mellow Lead"), "seed": 4403}),
    ("Dream Pop Tide", "Dmaj7 A Bm7 Gmaj7", "Pop",
     ("dream pop", "shimmer", "slow"),
     "Suspended dream-pop harmony with hazy pads and a shimmering bell lead", {
         "bpm": 84.0, "swing": 12.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Ambient", density=20.0, rest=52.0, tension=40.0),
         **bass("Pedal", "Synth Bass"), **comp("Sustained", "Quartal", "Warm Pad"),
         **drums("Ambient Pulse"), **sound("Warm Pad", "Glass Bells", "Breath Flute"), "seed": 4404}),
    ("Dub Techno Signal", "Dm7 Ebmaj7 Dm7 Gm7", "Electronic",
     ("dub techno", "deep", "delay"),
     "Deep dub chords, a restrained sub and a spacious, slowly unfolding pulse", {
         "bpm": 110.0, "swing": 4.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Ambient", density=18.0, rest=58.0, tension=34.0),
         **bass("Pedal", "Sub Bass"), **comp("Sustained", "Rootless B", "Warm Pad"),
         **drums("Ambient Pulse"), **sound("Warm Pad", "Electric Piano", "Mellow Lead"), "seed": 4501}),
    ("Italo Neon", "Am F C G", "Electronic",
     ("italo disco", "synth", "arpeggio"),
     "A bright Italo-disco sequence with octave synth bass and a radiant lead", {
         "bpm": 118.0, "swing": 5.0, "arpOn": True, "arpMode": "Up", "arpRate": "1/16",
         "arpOctaves": 2, "arpGate": 46.0, "improvSafety": "Strict",
         **improviser("Pop", improvRate="1/8", density=36.0, tension=30.0),
         **bass("Root Eighths", "Synth Bass"), **comp("Stabs", "Triad", "Warm Pad"),
         **drums("Pop"), **sound("Warm Pad", "Saw Lead", "Saw Lead"), "seed": 4502}),
    ("Liquid DnB Skyline", "Em7 Cmaj7 Gmaj7 D7", "Electronic",
     ("liquid drum and bass", "174 bpm", "half-time"),
     "Fluid 174 BPM bass motion and airy chords over a half-time drum feel", {
         "bpm": 174.0, "swing": 8.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Funk", improvRate="1/16", density=38.0, rest=24.0, tension=32.0),
         **bass("Funk", "Synth Bass"), **comp("Sustained", "Close", "Warm Pad"),
         **drums("Half-Time"), **sound("Warm Pad", "Glass Bells", "Mellow Lead"), "seed": 4503}),
    ("IDM Clockwork", "Dmaj7 Em7 F#m7 A7", "Electronic",
     ("idm", "7/8", "ratchet"),
     "An asymmetric 7/8 sequence with precise ratchets and a mechanical pulse", {
         "bpm": 126.0, "meter": "7/8", "swing": 2.0, "arpOn": True, "arpMode": "Up Down",
         "arpRate": "1/8", "arpRatchet": 2, "arpOctaves": 2, "arpGate": 44.0, "improvSafety": "Strict",
         **improviser("Modal", improvRate="1/8", density=28.0, rest=36.0, tension=48.0),
         **bass("Root Eighths", "Synth Bass"), **comp("Stabs", "Quartal", "Electric Piano"),
         **drums("Funk"), **sound("Electric Piano", "Marimba", "Mellow Lead"), "seed": 4504}),
    ("Synthwave Night Run", "Cm7 Ab Eb Bb", "Electronic",
     ("synthwave", "retro", "night drive"),
     "A mid-tempo analog-style bass line, steady rock drums and a cinematic saw melody", {
         "bpm": 104.0, "swing": 4.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Rock", improvRate="1/8", density=38.0, tension=46.0),
         **bass("Root Eighths", "Synth Bass"), **comp("Stabs", "Triad", "Warm Pad"),
         **drums("Rock"), **sound("Warm Pad", "Saw Lead", "Saw Lead"), "seed": 4505}),
    ("Minimal Techno Glass", "Dm7 Ebmaj7 Dm7 Ebmaj7", "Electronic",
     ("minimal techno", "hypnotic", "sequenced"),
     "A hypnotic two-chord techno loop with restrained stabs and a clockwork pulse", {
         "bpm": 120.0, "swing": 0.0, "arpOn": True, "arpMode": "Pedal", "arpRate": "1/16",
         "arpOctaves": 1, "arpGate": 32.0, "improvSafety": "Strict",
         **improviser("Modal", improvRate="1/8", density=18.0, rest=55.0, tension=30.0),
         **bass("Pedal", "Synth Bass"), **comp("Stabs", "Quartal", "Electric Piano"),
         **drums("Ambient Pulse"), **sound("Warm Pad", "Electric Piano", "Mellow Lead"), "seed": 4506}),
    ("Celtic Reel", "D A Bm G D A G A", "Classical",
     ("celtic folk", "6/8", "acoustic"),
     "A lively 6/8 folk dance with nimble plucks, bowed chords and a flute melody", {
         "bpm": 126.0, "meter": "6/8", "swing": 18.0, "arpOn": True, "arpMode": "Up Down",
         "arpRate": "1/8", "arpOctaves": 2, "arpGate": 54.0, "improvSafety": "Strict",
         **improviser("Classical", improvRate="1/8", density=44.0, rest=18.0),
         **bass("Two-Feel", "Upright Bass"), **comp("Stabs", "Triad", "String Ensemble"),
         **sound("String Ensemble", "Nylon Pluck", "Breath Flute"), "seed": 4601}),
    ("French Impression", "Cmaj7#11 Am7 Dmaj7#11 G7sus4", "Classical",
     ("impressionist", "lydian", "color harmony"),
     "Colorful Lydian chords, soft string voicings and an unhurried flute line", {
         "bpm": 78.0, "swing": 6.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Classical", improvRate="1/8", density=26.0, rest=42.0, tension=54.0),
         **bass("Pedal", "Upright Bass"), **comp("Sustained", "Quartal", "String Ensemble"),
         **sound("String Ensemble", "Glass Bells", "Breath Flute"), "seed": 4602}),
    ("Renaissance Consort", "Am E7 Am Dm E7 Am G C", "Classical",
     ("renaissance", "consort", "counterpoint"),
     "Measured consort textures with careful voice leading and a plucked continuo", {
         "bpm": 76.0, "arpOn": False, "voicesOn": True, "improvSafety": "Strict",
         **improviser("Classical", improvRate="1/4", density=22.0, rest=34.0),
         **bass("Two-Feel", "Upright Bass"), **comp("Sustained", "Close", "String Ensemble"),
         **sound("String Ensemble", "Nylon Pluck", "Breath Flute"), "seed": 4603}),
    ("Concerto Grosso", "D A/C# Bm F#m G D/F# Em A", "Classical",
     ("baroque", "ritornello", "ensemble"),
     "A bright baroque ritornello with answering instrumental phrases and a firm bass", {
         "bpm": 112.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Classical", improvRate="1/8", density=40.0, rest=18.0),
         **bass("Walking", "Upright Bass"), **comp("Stabs", "Close", "String Ensemble"),
         **drums("Ballad"), **sound("String Ensemble", "Nylon Pluck", "Breath Flute"), "seed": 4604}),
    ("Western Horizon", "Em C G D Em C B7 Em", "Cinematic",
     ("western score", "6/8", "open landscape"),
     "An open 6/8 frontier theme with a pedal bass, sweeping strings and a clear flute lead", {
         "bpm": 82.0, "meter": "6/8", "arpOn": False, "improvSafety": "Strict",
         **improviser("Cinematic", improvRate="1/8", density=28.0, rest=32.0, tension=36.0),
         **bass("Pedal", "Upright Bass"), **comp("Sustained", "Drop 2", "String Ensemble"),
         **drums("Ballad"), **sound("String Ensemble", "Nylon Pluck", "Breath Flute"), "seed": 4701}),
    ("Noir Clockwork", "Dm Bbmaj7 Gm7 A7b9", "Cinematic",
     ("film noir", "5/4", "suspense"),
     "A tense five-beat ostinato with shadowy harmony and sparse percussion", {
         "bpm": 92.0, "meter": "5/4", "arpOn": True, "arpMode": "Pedal", "arpRate": "1/8",
         "arpOctaves": 1, "arpGate": 42.0, "improvSafety": "Strict",
         **improviser("Cinematic", improvRate="1/8", density=26.0, rest=36.0, tension=76.0),
         **bass("Pedal", "Upright Bass"), **comp("Stabs", "Close", "String Ensemble"),
         **drums("Half-Time"), **sound("String Ensemble", "Marimba", "Mellow Lead"), "seed": 4702}),
    ("Aurora Ascending", "Cmaj7 G Am7 Fmaj7", "Cinematic",
     ("cinematic build", "uplifting", "strings"),
     "A luminous orchestral rise that grows from a quiet pulse into a wide ensemble", {
         "bpm": 78.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Cinematic", improvBuild=True, improvBuildBars=16, density=30.0, rest=22.0),
         **bass("Two-Feel", "Upright Bass"), **comp("Arpeggiated Pad", "Drop 2", "String Ensemble"),
         **drums("Ballad"), **sound("String Ensemble", "Glass Bells", "Brass Section"), "seed": 4703}),
    ("Glass Minimalism", "Cmaj7#11 Dmaj7#11 Cmaj7#11 Gsus2", "Ambient",
     ("minimalism", "lydian", "glass bells"),
     "A slow Lydian study with a ringing pad, isolated bells and almost no percussion", {
         "bpm": 64.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Ambient", density=12.0, rest=66.0, tension=28.0),
         **bass("Pedal", "Sub Bass"), **comp("Sustained", "Quartal", "Warm Pad"),
         **sound("Warm Pad", "Glass Bells", "Breath Flute"), "seed": 4801}),
    ("Shoegaze Cloudline", "Am7 Fmaj7 Cmaj7 Gsus2", "Ambient",
     ("shoegaze", "ambient rock", "wide"),
     "Soft drum pulses and sustained voices dissolve into a wide minor-key cloud", {
         "bpm": 88.0, "swing": 8.0, "arpOn": False, "improvSafety": "Strict",
         **improviser("Ambient", density=16.0, rest=58.0, tension=42.0),
         **bass("Pedal", "Synth Bass"), **comp("Arpeggiated Pad", "Close", "Warm Pad"),
         **drums("Ambient Pulse"), **sound("Warm Pad", "Electric Piano", "Mellow Lead"), "seed": 4802}),
]


PREMIUM_PRESET_NAMES = {preset[0] for preset in PREMIUM_PRESETS}


def all_presets():
    presets = []
    for name, progression, overrides in LEGACY_PRESETS:
        category, tags, description = METADATA[name]
        presets.append((name, progression, category, tags, description, upgraded(name, overrides)))
    return presets + NEW_PRESETS + PREMIUM_PRESETS


def coverage_problems(presets):
    resolved = [(category, {**DEFAULTS, **values}) for _, _, category, _, _, values in presets]
    problems = []
    if len(PREMIUM_PRESETS) != 30:
        problems.append(f"expected 30 premium presets, found {len(PREMIUM_PRESETS)}")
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


def preset_xml(name, progression, category, tags, description, values, schema_version=SCHEMA_VERSION):
    if category not in CATEGORIES:
        sys.exit(f"{name}: unknown category {category}")
    attributes = (f" category={quoteattr(category)} tags={quoteattr(','.join(tags))}"
                  f" author={quoteattr(AUTHOR)} description={quoteattr(description)}")
    parameters = "\n".join(
        f"    <PARAM id={quoteattr(key)} value=\"{stored_value(key, value):g}\"/>" for key, value in values.items())
    return (
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n"
        f"<ArpeVSTProState schema=\"{schema_version}\"{attributes}>\n"
        "  <Parameters>\n"
        f"{parameters}\n"
        "  </Parameters>\n"
        f"  <Progression text={quoteattr(progression)}/>\n"
        "</ArpeVSTProState>\n"
    )


def main():
    premium_only = sys.argv[1:] == ["--premium-only"]
    if sys.argv[1:] and not premium_only:
        sys.exit("usage: generate_presets.py [--premium-only]")
    presets = all_presets()
    names = [preset[0] for preset in presets]
    if len(set(names)) != len(names):
        sys.exit("preset names must be unique")
    problems = coverage_problems(presets)
    if problems:
        sys.exit("; ".join(problems))
    OUTPUT_FOLDER.mkdir(exist_ok=True)
    output_presets = PREMIUM_PRESETS if premium_only else presets
    generated = []
    for name, progression, category, tags, description, overrides in output_presets:
        values = {**DEFAULTS, **overrides}
        validate(name, values)
        schema_version = "3" if name in PREMIUM_PRESET_NAMES else SCHEMA_VERSION
        document = preset_xml(name, progression, category, tags, description, values, schema_version)
        generated.append((name, document))
    for name, document in generated:
        (OUTPUT_FOLDER / (name + PRESET_EXTENSION)).write_text(document, encoding="utf-8")
    if not premium_only:
        generated_names = set(names)
        for stale in OUTPUT_FOLDER.glob("*" + PRESET_EXTENSION):
            if stale.stem not in generated_names and ET.parse(stale).getroot().get("category") != "Songs":
                stale.unlink()
    print(f"{len(output_presets)} presets written to {OUTPUT_FOLDER}")

if __name__ == "__main__":
    main()
