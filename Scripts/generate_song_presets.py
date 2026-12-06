import json
import pathlib
from xml.sax.saxutils import quoteattr


OUTPUT_FOLDER = pathlib.Path(__file__).resolve().parent.parent / "Presets"
PARAMETER_TABLE = pathlib.Path(__file__).resolve().parent / "parameter_table.json"

TABLE = json.loads(PARAMETER_TABLE.read_text(encoding="utf-8"))["parameters"]
CHOICES = {entry["id"]: entry["choices"] for entry in TABLE if entry["kind"] == "choice"}
KINDS = {entry["id"]: entry["kind"] for entry in TABLE}


def default_value(entry):
    kind = entry["kind"]
    if kind == "choice":
        return entry["choices"][int(entry["default"])]
    if kind == "toggle":
        return bool(entry["default"])
    return float(entry["default"])


DEFAULTS = {entry["id"]: default_value(entry) for entry in TABLE}

STYLES = [
    ("Bebop", "A", "Minor"),
    ("Ballad", "C", "Major"),
    ("Blues", "E", "Minor"),
    ("Modal", "D", "Dorian"),
    ("Latin", "F", "Major"),
    ("Funk", "G", "Minor"),
    ("Pop", "A", "Major"),
    ("Rock", "E", "Minor"),
    ("Ambient", "C", "Major"),
    ("Classical", "D", "Major"),
    ("Cinematic", "D", "Minor"),
    ("Lo-Fi", "G", "Major"),
]

SECOND_KEYS = {
    "Bebop": ("A#", "Major", 180),
    "Ballad": ("D#", "Minor", 150),
    "Blues": ("A", "Major", 240),
    "Modal": ("G", "Mixolydian", 210),
    "Latin": ("A#", "Minor", 180),
    "Funk": ("F", "Major", 240),
    "Pop": ("C", "Major", 180),
    "Rock": ("A", "Major", 180),
    "Ambient": ("F", "Dorian", 150),
    "Classical": ("G", "Minor", 180),
    "Cinematic": ("A#", "Minor", 150),
    "Lo-Fi": ("D#", "Minor", 150),
}


def stored_value(key, value):
    kind = KINDS[key]
    if kind == "choice":
        return float(CHOICES[key].index(value))
    if kind == "toggle":
        return 1.0 if value else 0.0
    return float(value)


def duration_name(seconds):
    return f"{seconds // 60}-{seconds % 60:02d}"


def preset_xml(style, root, mode, seconds, seed):
    values = {**DEFAULTS,
        "bpm": 120,
        "meter": "4/4",
        "songOn": True,
        "songSource": "Style Template",
        "songStyle": style,
        "songRoot": root,
        "songMode": mode,
        "songForm": "Verse-Chorus-Bridge",
        "songLengthUnit": "Time",
        "songSeconds": seconds,
        "songFit": True,
        "songIntroBars": "4",
        "songVerses": 2,
        "songVerseBars": "8",
        "songPreChorus": True,
        "songPreChorusBars": "4",
        "songChoruses": 3,
        "songChorusBars": "8",
        "songBridges": 1,
        "songBridgeBars": "8",
        "songSolos": 1,
        "songSoloBars": "8",
        "songBreakdown": True,
        "songBreakdownBars": "8",
        "songOutroBars": "4",
        "songEnd": "Stop",
        "songSeed": seed,
        "songSeedLock": True,
        "drumGroove": "Follow Style",
        "drumFillBars": "8 bars",
        "drumComplexity": 60,
        "drumLockBass": 70,
        "drumGhost": 40,
        "drumHiHatOpen": 30,
        "drumFillStyle": "Auto",
        "drumVariation": 60,
        "drumFeel": 0,
        "drumHumanize": 30,
        "drumSongAware": True,
        "voicesOn": True,
        "arpOn": True,
        "improvOn": True,
        "bassOn": True,
        "compOn": True,
        "drumsOn": True,
        "improvStyle": style,
        "improvSafety": "Strict",
        "bassStyle": "Follow Style",
        "compPattern": "Follow Style",
        "drumGroove": "Follow Style",
    }
    parameters = "\n".join(
        f'    <PARAM id={quoteattr(key)} value="{stored_value(key, value):g}"/>'
        for key, value in values.items()
    )
    duration = duration_name(seconds)
    suffix = f"in {root} Minor" if mode == "Minor" else f"in {root}"
    description = f"{style} song preset at {duration}"
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n\n'
        f'<ArpeVSTProState schema="3" category={quoteattr("Songs")} tags={quoteattr("song," + style.lower())}'
        f' author={quoteattr("MetaGLSL")} description={quoteattr(description)}>\n'
        "  <Parameters>\n"
        f"{parameters}\n"
        "  </Parameters>\n"
        "  <Progression text=\"C G Am F\"/>\n"
        "</ArpeVSTProState>\n"
    ), suffix


def main():
    OUTPUT_FOLDER.mkdir(exist_ok=True)
    for stale in OUTPUT_FOLDER.glob("*Song*.arpepreset"):
        stale.unlink()

    count = 0
    for index, (style, root, mode) in enumerate(STYLES, start=1):
        seconds = 180
        document, suffix = preset_xml(style, root, mode, seconds, 10000 + index)
        name = f"{style} Song {duration_name(seconds)} {suffix}"
        path = OUTPUT_FOLDER / (name + ".arpepreset")
        path.write_text(document, encoding="utf-8")
        count += 1

        second_root, second_mode, second_seconds = SECOND_KEYS[style]
        document, suffix = preset_xml(style, second_root, second_mode, second_seconds, 20000 + index)
        name = f"{style} Song {duration_name(second_seconds)} {suffix}"
        path = OUTPUT_FOLDER / (name + ".arpepreset")
        path.write_text(document, encoding="utf-8")
        count += 1

    print(f"{count} song presets written to {OUTPUT_FOLDER}")


if __name__ == "__main__":
    main()
