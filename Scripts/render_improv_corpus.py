import os
import pathlib
import subprocess
import sys

REPOSITORY = pathlib.Path(__file__).resolve().parent.parent
TEST_RUNNER = REPOSITORY / "build" / "release" / "Release" / "ArpeTests.exe"
OUTPUT_FOLDER = REPOSITORY / "out" / "improv_corpus"
RENDER_TAG = "[.improvrender]"


def render(runner, folder):
    environment = dict(os.environ)
    environment["ARPE_IMPROV_RENDER_DIR"] = str(folder)
    return subprocess.run([str(runner), RENDER_TAG], env=environment, check=False).returncode


def main():
    runner = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else TEST_RUNNER
    if not runner.exists():
        print(f"Test runner not found: {runner}")
        return 1
    OUTPUT_FOLDER.mkdir(parents=True, exist_ok=True)
    status = render(runner, OUTPUT_FOLDER)
    if status == 0:
        print(f"Rendered {len(list(OUTPUT_FOLDER.glob('*.mid')))} MIDI files into {OUTPUT_FOLDER}")
    return status


if __name__ == "__main__":
    sys.exit(main())
