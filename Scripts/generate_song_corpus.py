import pathlib


OUTPUT = pathlib.Path(__file__).resolve().parent.parent / "Tests" / "Data" / "song_corpus.txt"
STYLES = [
    "Bebop",
    "Ballad",
    "Blues",
    "Modal",
    "Latin",
    "Funk",
    "Pop",
    "Rock",
    "Ambient",
    "Classical",
    "Cinematic",
    "Lo-Fi",
]
ROOTS = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]


def main():
    entries = []
    for style in STYLES:
        for root in ROOTS:
            for seed in (11, 2024):
                entries.append(f"{style}|{root}|{seed}|4/4|120")
    odd_roots = ["C", "F", "G"]
    for style in STYLES:
        for root in odd_roots:
            entries.append(f"{style}|{root}|71|3/4|120")
            entries.append(f"{style}|{root}|71|6/8|120")
    OUTPUT.write_text("\n".join(entries) + "\n", encoding="utf-8")
    print(f"{len(entries)} song corpus entries written to {OUTPUT}")


if __name__ == "__main__":
    main()
