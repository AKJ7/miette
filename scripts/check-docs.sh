#!/usr/bin/env bash
# Checks the examples and the documentation:
#
#   1. the examples build without warnings, and print what is in examples/expected/, standard error included; `main` and
#      `panic` end with an error;
#   2. every C++ paragraph in README.md and docs/*.md is in an example, and every block of output in
#      an expected one, so what the documentation shows compiles and is true;
#   3. links between the documents, and the examples they name, exist;
#   4. the pictures in the README are what the example `showcase` prints (scripts/gen-showcase.py);
#   5. the API reference builds without warnings.
#
#   scripts/check-docs.sh             check
#   scripts/check-docs.sh --update    write examples/expected/ from what the examples print, and the pictures
#
# Error messages of the system in the expected output are those of Linux.

set -euo pipefail

cd "$(dirname "$0")/.."

fail() {
    echo "error: $*" >&2
    exit 1
}

# The exit statuses of the examples that fail on purpose; 134 is that of abort().
declare -A statuses=([main]=2 [panic]=134)

echo "== examples"
cx build --examples --deny-warnings
for example in examples/*.cpp; do
    name=$(basename "$example" .cpp)
    expected=examples/expected/$name.txt
    status=0
    output=$("target/debug/examples/$name" 2>&1) || status=$?
    ((status == ${statuses[$name]:-0})) || fail "the example $name ended with the status $status"
    output=${output//"$PWD/"/} # the place of a panic
    if [[ $output == "this compiler has no reflection" ]]; then
        echo "skipped: the example $name needs the profile cxx26 and a compiler with reflection"
        continue
    fi
    if [[ ${1:-} == --update ]]; then
        printf '%s\n' "$output" >"$expected"
    else
        diff -u "$expected" <(printf '%s\n' "$output") || fail "the example $name prints something else"
    fi
done

echo "== documents"
python3 - README.md docs/*.md <<'PYTHON'
import os
import re
import sys
from pathlib import Path


def normalized(text):
    """The lines without their indentation, between line ends."""
    return "\n" + "\n".join(line.strip() for line in text.splitlines()) + "\n"


def anchor(heading):
    """The anchor GitHub gives a heading."""
    return re.sub(r"[^\w\- ]", "", heading.strip().lower()).replace(" ", "-")


sources = {
    "cpp": [normalized(p.read_text()) for p in Path("examples").glob("*.cpp")],
    "text": [normalized(p.read_text()) for p in Path("examples/expected").glob("*.txt")],
}
documents = {Path(name): Path(name).read_text() for name in sys.argv[1:]}
anchors = {path: {anchor(h) for h in re.findall(r"^#+ (.*)", text, re.M)} for path, text in documents.items()}
errors = []
for path, text in documents.items():
    for language, block in re.findall(r"^ *```(\w+)\n(.*?)^ *```", text, re.M | re.S):
        for paragraph in re.split(r"\n\s*\n", block.strip("\n")) if language in sources else []:
            if not any(normalized(paragraph) in source for source in sources[language]):
                errors.append(f"{path}: not in any example:\n{paragraph}")
    prose = re.sub(r"^ *```.*?^ *```|`[^`\n]*`(?!\])", "", text, flags=re.M | re.S)
    for link in re.findall(r"\]\(([^)]+)\)", prose):
        if "://" in link:
            continue
        name, _, fragment = link.partition("#")
        target = Path(os.path.normpath(path.parent / name)) if name else path
        if not target.exists():
            errors.append(f"{path}: no file for the link {link}")
        elif fragment and fragment not in anchors.get(target, set()):
            errors.append(f"{path}: no heading for the link {link}")
    for name in re.findall(r"`((?:examples|docs|scripts)/[\w./-]+)`", text):
        if not Path(name).exists():
            errors.append(f"{path}: {name} doesn't exist")
listed = set(re.findall(r"^\| `(\w+)` \|", documents[Path("README.md")].split("## Examples")[1], re.M))
present = {p.stem for p in Path("examples").glob("*.cpp")}
if listed != present:
    errors.append(f"README.md: the table of examples differs from examples/: {sorted(listed ^ present)}")
print("\n".join(errors), end="\n" if errors else "")
sys.exit(bool(errors))
PYTHON

echo "== pictures"
if [[ ${1:-} == --update ]]; then
    scripts/gen-showcase.py
else
    scripts/gen-showcase.py --check
fi

echo "== API reference"
log=$(cx doc --no-deps 2>&1) || fail "cx doc failed: $log"
# Doxygen doesn't know the tags of the README's banner, which has a dark version.
if grep warning <<<"$log" | grep -vE 'README\.md:[0-9]+: warning: Unsupported xml/html tag </?(picture|source)> found' >&2; then
    fail "cx doc has warnings"
fi

echo "docs: ok"
