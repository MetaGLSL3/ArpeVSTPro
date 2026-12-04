import argparse
import os
import pathlib
import subprocess
import sys
import urllib.request
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGIN = ROOT / "build" / "release" / "ArpeVSTPro_artefacts" / "Release" / "VST3" / "ArpeVST Pro.vst3"
SDK_BUILD = ROOT / "build" / "vst3sdk"
VALIDATOR = SDK_BUILD / "bin" / "Release" / "validator.exe"
PLUGINVAL_VERSION = "1.0.4"
PLUGINVAL_DIR = ROOT / "build" / "tools" / "pluginval"
PLUGINVAL = PLUGINVAL_DIR / "pluginval.exe"
PLUGINVAL_ARCHIVE = PLUGINVAL_DIR / "pluginval_Windows.zip"
PLUGINVAL_URL = (
    "https://github.com/Tracktion/pluginval/releases/download/v"
    + PLUGINVAL_VERSION
    + "/pluginval_Windows.zip"
)
PLUGINVAL_LOGS = PLUGINVAL_DIR / "logs"
STRICTNESS_LEVEL = "10"
SDK_ENVIRONMENT = "VST3_SDK_DIR"
SDK_OPTIONS = [
    "-DSMTG_ENABLE_VSTGUI_SUPPORT=OFF",
    "-DSMTG_ENABLE_VST3_PLUGIN_EXAMPLES=OFF",
    "-DSMTG_ENABLE_VST3_HOSTING_EXAMPLES=ON",
    "-DSMTG_CREATE_PLUGIN_LINK=OFF",
    "-DSMTG_RUN_VST_VALIDATOR=OFF",
]
SUCCESS = 0
FAILURE = 1


def run(command):
    print(" ".join(str(part) for part in command), flush=True)
    return subprocess.run([str(part) for part in command]).returncode


def build_validator(sdk):
    if VALIDATOR.exists():
        return SUCCESS
    configure = ["cmake", "-S", sdk, "-B", SDK_BUILD, "-A", "x64", *SDK_OPTIONS]
    if run(configure) != SUCCESS:
        return FAILURE
    return run(["cmake", "--build", SDK_BUILD, "--config", "Release", "--target", "validator"])


def installed_pluginval_version():
    if not PLUGINVAL.exists():
        return None
    result = subprocess.run([str(PLUGINVAL), "--version"], capture_output=True, text=True)
    return result.stdout.strip()


def fetch_pluginval():
    if installed_pluginval_version() == "pluginval - " + PLUGINVAL_VERSION:
        return SUCCESS
    PLUGINVAL_DIR.mkdir(parents=True, exist_ok=True)
    print("download " + PLUGINVAL_URL, flush=True)
    urllib.request.urlretrieve(PLUGINVAL_URL, PLUGINVAL_ARCHIVE)
    with zipfile.ZipFile(PLUGINVAL_ARCHIVE) as archive:
        archive.extractall(PLUGINVAL_DIR)
    return SUCCESS if PLUGINVAL.exists() else FAILURE


def run_validator():
    return run([VALIDATOR, PLUGIN])


def run_pluginval(skip_gui_tests):
    options = ["--skip-gui-tests"] if skip_gui_tests else []
    return run(
        [
            PLUGINVAL,
            "--strictness-level",
            STRICTNESS_LEVEL,
            "--validate-in-process",
            *options,
            "--vst3validator",
            VALIDATOR,
            "--output-dir",
            PLUGINVAL_LOGS,
            "--validate",
            PLUGIN,
        ]
    )


def main():
    parser = argparse.ArgumentParser(description="Validate the ArpeVST Pro VST3 with the Steinberg validator and pluginval")
    parser.add_argument("--vst3-sdk", default=os.environ.get(SDK_ENVIRONMENT), help="Path to the VST3 SDK sources")
    parser.add_argument("--skip-gui-tests", action="store_true", help="Skip the pluginval editor tests")
    arguments = parser.parse_args()

    if not PLUGIN.exists():
        print("Build the release preset first: " + str(PLUGIN))
        return FAILURE
    if arguments.vst3_sdk is None and not VALIDATOR.exists():
        print("Pass --vst3-sdk or set " + SDK_ENVIRONMENT)
        return FAILURE

    steps = [
        ("build validator", lambda: build_validator(arguments.vst3_sdk)),
        ("fetch pluginval", fetch_pluginval),
        ("Steinberg validator", run_validator),
        ("pluginval", lambda: run_pluginval(arguments.skip_gui_tests)),
    ]
    for name, step in steps:
        if step() != SUCCESS:
            print(name + ": FAILED")
            return FAILURE
        print(name + ": OK", flush=True)
    return SUCCESS


if __name__ == "__main__":
    sys.exit(main())
