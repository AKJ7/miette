#!/usr/bin/env bash
# Compares this version with the last release, the newest v* tag:
#
#   1. the API, with `cx semver-check`: fails when a change needs a bigger version bump;
#   2. what is printed: when an expected output in tests/ or examples/ changed, the newest entry of CHANGELOG.md must have a
#      section "Changed" or "Fixed", and with "Changed", the version must be a new minor release.
#
#   scripts/check-semver.sh
#
# Needs Clang and the git tags, but no registry: the tagged sources are published into an index under target/semver/. Until
# the version in cx.toml is bumped, the API is checked as the next minor release.
#
# cx compares class templates, such as Label, only by name, and concepts not at all: the test suite has to notice those.

set -euo pipefail

cd "$(dirname "$0")/.."
fail() {
    echo "error: $*" >&2
    exit 1
}
version_of() { sed -n 's/^version = "\(.*\)"/\1/p' "$1" | head -1; }

if [[ -z "$(git tag --list 'v*')" ]]; then
    [[ "$(git rev-parse --is-shallow-repository)" == false ]] || fail "no tags in this shallow clone: fetch them"
    echo "semver: no release to compare with: skipped"
    exit 0
fi
tag=$(git describe --tags --abbrev=0 --match 'v*') || fail "no v* tag is an ancestor of HEAD"
baseline=$(git show "$tag:cx.toml" | version_of /dev/stdin)
version=$(version_of cx.toml)
IFS=. read -r major minor _ <<<"$baseline"
bumped=$version
[[ $version != "$baseline" ]] || bumped=$major.$((minor + 1)).0

echo "== output since $tag"
changed=$(git diff --name-only --no-renames --diff-filter=a "$tag" -- 'tests/cases/*.txt' 'tests/data/*.sarif' 'examples/expected/*.txt')
if [[ -n $changed ]]; then
    echo "$changed"
    entry=$(awk '/^## / { if (++n > 1) exit } n' CHANGELOG.md)
    [[ $(head -1 <<<"$entry") != *"$baseline"* ]] || fail "the output changed, but CHANGELOG.md has no entry after $baseline"
    grep -qE '^### (Changed|Fixed)' <<<"$entry" ||
        fail "the output changed, but the newest entry of CHANGELOG.md has no section \"Changed\" or \"Fixed\""
    if grep -q '^### Changed' <<<"$entry" && [[ $bumped == "$major.$minor."* ]]; then
        fail "\"Changed\" in CHANGELOG.md needs a new minor release, and $version is a patch of $baseline"
    fi
fi
echo "ok"

echo "== API since $tag"
work=$PWD/target/semver
rm -rf "$work"
mkdir -p "$work/baseline" "$work/current"
result=$(scripts/local-index.sh "$work")
export CX_REGISTRY=file://$work/index
# From the index instead of from git, which an index refuses.
use_index() { sed -i.bak "s/^result = { git = [^,}]*, tag = [^,}]*/result = { version = \"^${result%.*}\"/" "$1/cx.toml"; }

git archive "$tag" | tar -x -C "$work/baseline"
use_index "$work/baseline"
(cd "$work/baseline" && cx publish -q --index "$work/index" --no-verify --no-semver-check)

# The working tree, in a copy, so that the version can be changed.
cp -R cx.toml include src "$work/current/"
use_index "$work/current"
sed -i.bak "s/^version = \"$version\"/version = \"$bumped\"/" "$work/current/cx.toml"

# cx compiles every public header, and <miette/testing.hpp> needs GoogleTest's.
gtest=$(scripts/dependency-dir.sh googletest)
export CPLUS_INCLUDE_PATH=$gtest/googletest/include:$gtest/googlemock/include${CPLUS_INCLUDE_PATH:+:$CPLUS_INCLUDE_PATH}

(cd "$work/current" && cx semver-check --index "$work/index" --color never) ||
    fail "the API of $bumped isn't compatible with $baseline, or it can't be compared"
echo "semver: ok"
