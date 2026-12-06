import argparse
import json
import os
import pathlib
import subprocess
import sys

REPOSITORY = pathlib.Path(__file__).resolve().parent.parent
TEST_RUNNER = REPOSITORY / "build" / "release" / "Release" / "ArpeTests.exe"
OUTPUT_FOLDER = REPOSITORY / "out" / "improv_corpus_phase64"
RENDER_TAG = "[.improvrender]"
IMPROV_STYLE_COUNT = 12
IMPROV_FIRST_SEED = 1
IMPROV_SEED_COUNT = 3
SUMMARY_FILENAME = "improv_baseline_summary.json"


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

    midi_files = list(output_folder.glob("*.mid"))
    report_files = [
        path for path in output_folder.glob("*.json") if path.name != SUMMARY_FILENAME
    ]
    corpus_count = sum(
        1 for line in (REPOSITORY / "Tests" / "Data" / "improv_corpus.txt").read_text(
            encoding="utf-8"
        ).splitlines() if "|" in line
    )
    expected_count = corpus_count * IMPROV_STYLE_COUNT * IMPROV_SEED_COUNT
    if len(midi_files) != expected_count or len(report_files) != expected_count:
        print(
            f"Expected {expected_count} MIDI files and reports; "
            f"found {len(midi_files)} MIDI files and {len(report_files)} reports in {output_folder}"
        )
        return 1

    cases = []
    case_keys = set()
    styles = set()
    progressions = set()
    seeds = set()
    product_versions = set()
    for path in sorted(report_files):
        report = json.loads(path.read_text(encoding="utf-8"))
        if report["report_schema"] != 1:
            print(f"Unsupported report schema in {path}")
            return 1
        metrics = report["metrics"]
        case = {
            "progression": report["progression_name"],
            "style": report["style"],
            "seed": int(report["seed"]),
            "key_or_tonal_center": report["metadata"]["key_or_tonal_center"],
            "mode": report["metadata"]["mode"],
            "meter": (
                f'{report["metadata"]["meter_numerator"]}/'
                f'{report["metadata"]["meter_denominator"]}'
            ),
            "global": metrics["global"],
            "per_phrase": metrics["per_phrase"],
            "per_chord": metrics["per_chord"],
            "first_failure": metrics["first_failure"],
        }
        case_key = (case["progression"], case["style"], case["seed"])
        if case_key in case_keys:
            print(f"Duplicate corpus case in {path}: {case_key}")
            return 1
        case_keys.add(case_key)
        styles.add(case["style"])
        progressions.add(case["progression"])
        seeds.add(case["seed"])
        product_versions.add(report["product_version"])
        cases.append(case)

    expected_seeds = set(range(IMPROV_FIRST_SEED, IMPROV_FIRST_SEED + IMPROV_SEED_COUNT))
    if (
        len(case_keys) != expected_count
        or len(styles) != IMPROV_STYLE_COUNT
        or len(progressions) != corpus_count
        or seeds != expected_seeds
        or len(product_versions) != 1
    ):
        print(
            "The rendered report matrix is incomplete or inconsistent: "
            f"{len(progressions)} progressions, {len(styles)} styles, seeds {sorted(seeds)}"
        )
        return 1

    summary = {
        "report_schema": 1,
        "product_version": product_versions.pop(),
        "generator_revision": revision,
        "generator_working_tree_dirty": dirty,
        "case_count": len(cases),
        "cases": cases,
    }
    summary_path = output_folder / SUMMARY_FILENAME
    summary_path.write_text(
        json.dumps(summary, ensure_ascii=True, indent=2, sort_keys=True, allow_nan=False) + "\n",
        encoding="utf-8",
    )
    print(
        f"Rendered {len(midi_files)} MIDI files and reports plus the baseline summary "
        f"into {output_folder}"
    )
    return status


if __name__ == "__main__":
    sys.exit(main())
