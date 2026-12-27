#!/usr/bin/env bash
# Does everything `cx publish` does, except for uploading.
#
#   scripts/check-publish.sh [--registry NAME | --index DIR]
#
# While cx.toml takes `result` from GitHub, which a registry refuses, this checks a copy of the
# package under target/publish/ that takes it from an index made for the check. Nothing leaves the machine.

set -euo pipefail

cd "$(dirname "$0")/.."

if ! grep -q '^result = { git = ' cx.toml; then
    exec cx publish --dry-run "$@"
fi

result=$(scripts/dependency-dir.sh result)
version=$(sed -n 's/^version = "\(.*\)"/\1/p' "$result/cx.toml" | head -1)
work=$PWD/target/publish
rm -rf "$work"
mkdir -p "$work/index" "$work/result" "$work/miette"
echo 'dl = "archives/{name}-{version}.tar.gz"' >"$work/index/config.toml"

# Copies, because cx writes into the directory of the package.
tar -c -C "$result" --exclude=./.git --exclude=./.cx-ok . | tar -x -C "$work/result"
cx package --list -q | tar -c -T - | tar -x -C "$work/miette"
(cd "$work/result" && cx publish -q --index "$work/index" --no-verify --no-semver-check)
sed -i.bak "s/^result = { git = [^,}]*, tag = [^,}]*/result = { version = \"^${version%.*}\"/" "$work/miette/cx.toml"
rm "$work/miette/cx.toml.bak"

cd "$work/miette"
export CX_REGISTRY=file://$work/index
cx publish --dry-run --index "$work/index" --no-semver-check
echo "publish: ok, with result $version from a local index; a release needs it in a registry"
