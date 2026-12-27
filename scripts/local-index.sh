#!/usr/bin/env bash
# Makes a package index in DIR/index that has the `result` package miette is built with, and prints the version of it. The
# checks use it because a registry has no `result` yet.
#
#   scripts/local-index.sh DIR

set -euo pipefail

cd "$(dirname "$0")/.."

work=$1
result=$(scripts/dependency-dir.sh result)
mkdir -p "$work/index" "$work/result"
echo 'dl = "archives/{name}-{version}.tar.gz"' >"$work/index/config.toml"
# A copy, because cx writes into the directory of the package.
tar -c -C "$result" --exclude=./.git --exclude=./.cx-ok . | tar -x -C "$work/result"
(cd "$work/result" && cx publish -q --index "$work/index" --no-verify --no-semver-check >&2)
sed -n 's/^version = "\(.*\)"/\1/p' "$result/cx.toml" | head -1
