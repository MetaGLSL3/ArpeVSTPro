import pathlib
import re
import subprocess
import sys

C_LIKE = {".h", ".cpp", ".vert", ".frag", ".glsl"}
INNO_LIKE = {".iss"}
HASH_LIKE = {".py", ".yml", ".cmake"}
C_TOKEN = re.compile(
    r'R"([^()\\ ]{0,16})\(.*?\)\1"'
    r'|"(?:\\.|[^"\\\n])*"'
    r"|(?<![0-9A-Za-z_])'(?:\\.|[^'\\\n])+'"
    r"|(?P<comment>//|/\*)",
    re.DOTALL,
)
HASH_TOKEN = re.compile(
    r'"(?:\\.|[^"\\\n])*"'
    r"|'(?:\\.|[^'\\\n])*'"
    r"|(?P<comment>(?:(?<=\s)|^)#(?!!))",
    re.MULTILINE,
)
XML_TOKEN = re.compile(r"(?P<comment><!--)")
INNO_TOKEN = re.compile(
    r'"[^"\n]*"'
    r"|'[^'\n]*'"
    r"|(?P<comment>^[ \t]*;|//|\(\*|\{[ \t])",
    re.MULTILINE,
)


def pattern_for(path):
    if path.suffix in C_LIKE:
        return C_TOKEN
    if path.suffix in HASH_LIKE or path.name == "CMakeLists.txt":
        return HASH_TOKEN
    if path.suffix == ".svg":
        return XML_TOKEN
    if path.suffix in INNO_LIKE:
        return INNO_TOKEN
    return None


def violations(path):
    pattern = pattern_for(path)
    if pattern is None:
        return
    text = path.read_text(encoding="utf-8")
    for match in pattern.finditer(text):
        if match.group("comment"):
            yield text.count("\n", 0, match.start()) + 1


def main():
    listed = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard"],
        capture_output=True, text=True, check=True,
    ).stdout.splitlines()
    found = [f"{name}:{line}" for name in listed for line in violations(pathlib.Path(name))]
    print("\n".join(found))
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
