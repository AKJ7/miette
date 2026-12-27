#!/usr/bin/env bash
# Prints the directory with the sources of a dependency, which cx fetches first if needed.
#
#   scripts/dependency-dir.sh NAME

set -euo pipefail

cd "$(dirname "$0")/.."

# Without jq, which not every CI image has. Of a dependency, metadata has the name, the version, the source and the kind
# before the directory.
dir=$(cx metadata | tr -d '\n' | grep -oE "\"name\": *\"$1\", *\"version\"[^{}]*\"source_dir\": *\"[^\"]*\"" |
    sed 's/.*"\(.*\)"$/\1/' || true)
[[ -d $dir ]] || {
    echo "error: cx has no sources of the dependency $1" >&2
    exit 1
}
echo "$dir"
