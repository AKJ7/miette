#!/usr/bin/env bash
# Compares the expected output in tests/cases/ with that of Rust's miette, which tools/upstream/ runs. Needs Cargo, which nothing
# else here does.
#
#   scripts/check-upstream.sh                     check that the files are what the pinned version writes
#   scripts/check-upstream.sh --version 7.7.0     show what another version writes differently; changes nothing
#   scripts/check-upstream.sh --update            write the files with the pinned version
#   scripts/check-upstream.sh --newest            fail when crates.io has a newer version than the pinned one
#
# The parts of a file that a comment at its top names are left alone.
#
# To follow a new version of miette:
#
#   1. read its changelog; `--version` shows what looks different, but not what is new in the API;
#   2. add what is new to the library, and to docs/rust-to-cpp.md;
#   3. set the version in tools/upstream/Cargo.toml, and write the files with `--update`;
#   4. make the tests pass;
#   5. add an entry to CHANGELOG.md, and the version to README.md, tests/cases/README.md and docs/.

set -euo pipefail

cd "$(dirname "$0")/.."

fail() {
    echo "error: $*" >&2
    exit 1
}

tool=tools/upstream
pinned=$(sed -n 's/^miette = { version = "=\([^"]*\)".*/\1/p' "$tool/Cargo.toml")
[[ -n $pinned ]] || fail "no version of miette in $tool/Cargo.toml"
version=$pinned
mode=check
case "${1:-}" in
"") ;;
--version)
    version=${2:-}
    [[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+[0-9A-Za-z.+-]*$ ]] || fail "--version needs a version, such as 7.7.0"
    ;;
--update) mode=update ;;
--newest) mode=newest ;;
*) fail "unknown argument $1" ;;
esac

if [[ $mode == newest ]]; then
    index=$(curl -sSf --retry 3 --max-time 30 https://index.crates.io/mi/et/miette) || fail "crates.io doesn't answer"
    newest=$(python3 -c '
import json, sys
versions = [entry["vers"] for entry in map(json.loads, sys.stdin) if not entry["yanked"]]
print(max((v for v in versions if "-" not in v), key=lambda v: [int(n) for n in v.split("+")[0].split(".")]))
' <<<"$index")
    if [[ $(printf '%s\n' "$newest" "$pinned" | sort -V | tail -1) != "$pinned" ]]; then
        fail "miette $newest is out, and the expected output is that of $pinned.
See what is different with: scripts/check-upstream.sh --version $newest"
    fi
    echo "upstream: $pinned is the newest miette"
    exit 0
fi

work=target/upstream
out=$work/cases-$version
rm -rf "$out"
mkdir -p "$out"
export CARGO_TARGET_DIR=$PWD/$work/build
locked=(--locked)
if [[ $version != "$pinned" ]]; then
    # A copy, so that the pinned version and its lock file stay.
    rm -rf "$work/tool"
    mkdir -p "$work/tool"
    cp -R "$tool/Cargo.toml" "$tool/Cargo.lock" "$tool/src" "$work/tool/"
    sed -i.bak "s/^miette = { version = \"=$pinned\"/miette = { version = \"=$version\"/" "$work/tool/Cargo.toml"
    tool=$work/tool
    locked=()
fi
cargo build -q "${locked[@]}" --manifest-path "$tool/Cargo.toml" || fail "$tool doesn't build with miette $version"
"$CARGO_TARGET_DIR/debug/upstream-cases" tests/cases "$out"

if [[ $mode == update ]]; then
    cp "$out"/*.txt tests/cases/
    echo "upstream: wrote tests/cases/ with miette $version"
elif diff -ru --exclude=README.md tests/cases "$out"; then
    echo "upstream: ok, the expected output is that of miette $version"
elif [[ $version == "$pinned" ]]; then
    fail "miette $version writes something else"
else
    echo "upstream: miette $version writes the above differently"
fi
