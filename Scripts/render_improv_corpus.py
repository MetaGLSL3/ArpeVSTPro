import argparse
import os
import pathlib
import subprocess
import sys

REPOSITORY = pathlib.Path(__file__).resolve().parent.parent
TEST_RUNNER = REPOSITORY / "build" / "release" / "Release" / "ArpeTests.exe"
OUTPUT_FOLDER = REPOSITORY / "out" / "improv_corpus"
RENDER_TAG = "[.improvrender]"
IMPROV_STYLE_COUNT = 12


def render(runner, folder, revision, dirty):
    environment = dict(os.environ)
    environment["ARPE_IMPROV_RENDER_DIR"] = str(folder)
    environment["ARPE_IMPROV_GENERATOR_REVISION"] = revision
    environment["ARPE_IMPROV_GENERATOR_DIRTY"] = "true" if dirty else "false"
    return subprocess.run([str(runner), RENDER_TAG], env=environment, check=False).returncode


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("runner", nargs="?", type=pathlib.Path, default=TEST_RUNNER)
    parser.add_argument("--output-dir", type=pathlib.Path, default=OUTPUT_FOLDER)
    arguments = parser.parse_args()
    runner = arguments.runner.resolve()
    output_folder = arguments.output_dir.resolve()
    if not runner.exists():
        print(f"Test runner not found: {runner}")
        return 1
    output_folder.mkdir(parents=True, exist_ok=True)
    revision = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=REPOSITORY, text=True
    ).strip()
    dirty = bool(subprocess.check_output(
        ["git", "status", "--porcelain"], cwd=REPOSITORY, text=True
    ).strip())
    status = render(runner, output_folder, revision, dirty)
    if status != 0:
        return status

    midi_count = len(list(output_folder.glob("*.mid")))
    report_count = len(list(output_folder.glob("*.json")))
    corpus_count = sum(
        1 for line in (REPOSITORY / "Tests" / "Data" / "improv_corpus.txt").read_text(
            encoding="utf-8"
        ).splitlines() if "|" in line
    )
    expected_count = corpus_count * IMPROV_STYLE_COUNT
    if midi_count != expected_count or report_count != expected_count:
        print(
            f"Expected {expected_count} MIDI files and reports; "
            f"found {midi_count} MIDI files and {report_count} reports in {output_folder}"
        )
        return 1
    print(f"Rendered {midi_count} MIDI files and reports into {output_folder}")
    return status


if __name__ == "__main__":
    sys.exit(main())
