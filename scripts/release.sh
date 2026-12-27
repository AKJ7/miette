#!/usr/bin/env bash
# Checks a release of `miette` and, with --publish, publishes it and tags it.
#
#   scripts/release.sh                          every check, then a dry run of `cx publish`
#   scripts/release.sh --publish                ... then `cx publish` and `git tag vX.Y.Z`
#   scripts/release.sh --publish --index DIR    publish into a static index instead
#   scripts/release.sh --publish --registry N   publish to a named registry
#
# Stops at the first failure. Steps:
#   1. the working tree is clean and on `main`, the version is new, the newest entry of CHANGELOG.md is for it, and no
#      file mentions the private planning; the vcpkg manifests have the version; with --publish, `result` comes from a
#      registry;
#   2. the package has the files it should;
#   3. the tests in the profiles debug, release and asan, with warnings as errors, for GCC and Clang;
#   4. the consumer project, with cx (scripts/check-consumer.sh) and with CMake (scripts/check-cmake.sh);
#   5. the headers in other configurations (scripts/check-headers.sh), for GCC and Clang;
#   6. the examples and the documentation (scripts/check-docs.sh);
#   7. the debugger views (scripts/check-debuggers.sh) and the module (scripts/check-module.sh);
#   8. the output against Rust's miette (scripts/check-upstream.sh) and against the schema of SARIF (scripts/check-sarif.sh), and
#      the API and the output against the last release (scripts/check-semver.sh);
#   9. `cx publish --dry-run` (scripts/check-publish.sh), then with --publish: `cx publish` and the git tag.

set -euo pipefail

cd "$(dirname "$0")/.."

publish=false
registry_args=()
while [[ $# -gt 0 ]]; do
    case "$1" in
    --publish) publish=true ;;
    --index | --registry)
        [[ $# -ge 2 ]] || {
            echo "error: $1 needs a value" >&2
            exit 2
        }
        registry_args+=("$1" "$2")
        shift
        ;;
    -h | --help)
        sed -n '2,21p' "$0" | sed 's/^# \{0,1\}//'
        exit 0
        ;;
    *)
        echo "error: unknown argument $1" >&2
        exit 2
        ;;
    esac
    shift
done

step() { printf '\n\033[1m==> %s\033[0m\n' "$*"; }
fail() {
    echo "error: $*" >&2
    exit 1
}

version=$(sed -n 's/^version = "\(.*\)"/\1/p' cx.toml | head -1)
[[ -n "$version" ]] || fail "no version in cx.toml"

step "release $version: checking the working tree"
[[ -z "$(git status --porcelain)" ]] || fail "the working tree has uncommitted changes"
[[ "$(git branch --show-current)" == main ]] || fail "this isn't the branch main"
! git rev-parse -q --verify "refs/tags/v$version" >/dev/null || fail "tag v$version exists already: bump the version"
newest=$(sed -n 's/^## \[\{0,1\}\([^] ]*\).*/\1/p' CHANGELOG.md | head -1)
[[ "$newest" == "$version" ]] || fail "the newest entry of CHANGELOG.md is '$newest', not '$version'"
if git grep -inE 'road.?map'; then
    fail "these lines mention the private planning"
fi
for manifest in vcpkg.json ports/miette/vcpkg.json; do
    grep -q "\"version\": \"$version\"" "$manifest" || fail "$manifest doesn't have the version $version"
done
grep -q "find_package(miette ${version%.*} " consumer/CMakeLists.txt || fail "consumer/CMakeLists.txt asks for another version"
if $publish && grep -qE '^result = \{ (path|git) = ' cx.toml; then
    fail "cx.toml takes \`result\` from a directory or from git, which a registry refuses: use its version"
fi

step "files of the package"
files=$(cx package --list -q)
echo "$files"
for file in cx.toml README.md CHANGELOG.md LICENSE LICENSE-miette LICENSE-third-party include/miette/miette.hpp \
    modules/miette.cppm tools/gdb/miette_printers.py tools/lldb/miette_formatters.py tools/natvis/miette.natvis; do
    grep -qxF "$file" <<<"$files" || fail "the package doesn't have $file"
done
if grep -E '^(docs|consumer|scripts|target|\.github)/' <<<"$files"; then
    fail "these files don't belong in the package"
fi

for cxx in g++ clang++; do
    for profile in debug release asan; do
        step "tests: $cxx, $profile"
        CXX=$cxx cx test --profile "$profile" --deny-warnings
    done
done

step "consumer project"
scripts/check-consumer.sh
scripts/check-cmake.sh --tests

for cxx in g++ clang++; do
    step "headers: $cxx"
    CXX=$cxx scripts/check-headers.sh
done

step "examples and documentation"
scripts/check-docs.sh

step "debugger views"
scripts/check-debuggers.sh

step "module"
scripts/check-module.sh

step "output: miette, and SARIF"
scripts/check-upstream.sh
scripts/check-sarif.sh

step "changes since the last release"
CXX=clang++ scripts/check-semver.sh

step "publish (dry run)"
scripts/check-publish.sh "${registry_args[@]}"

if $publish; then
    step "publish"
    cx publish "${registry_args[@]}"
    git tag -a "v$version" -m "miette $version"
    echo "tagged v$version; push it with: git push origin v$version"
else
    echo
    echo "all checks passed; run with --publish to publish $version"
fi
