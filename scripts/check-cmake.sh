#!/usr/bin/env bash
# Checks the CMake build: installs the library with CMake into target/cmake/, static and shared, builds consumer/ against each,
# also with hidden symbols, and compares what it prints.
#
#   scripts/check-cmake.sh              the installed library, static and shared
#   scripts/check-cmake.sh --tests      also runs the test suite, and compares what the examples print; on Linux, with Ninja or Make
#
# Uses CMake's default compiler and generator, or those of $CXX and $CMAKE_GENERATOR. $JOBS limits how many compilers each of the
# two or three parts, which run at the same time, starts. $RESULT_SOURCE_DIR and $GOOGLETEST_SOURCE_DIR are checkouts to use
# instead of fetching `result` and GoogleTest.

set -euo pipefail

cd "$(dirname "$0")/.."
root=$PWD
[[ ${OS:-} != Windows_NT ]] || root=$(pwd -W) # a path CMake understands
work=$root/target/cmake
fail() {
    echo "error: $*" >&2
    exit 1
}

# Expanded as ${sources[@]+...}: to the Bash 3.2 of macOS, an empty array is an unbound variable.
sources=()
[[ -z ${RESULT_SOURCE_DIR:-} ]] || sources+=("-DFETCHCONTENT_SOURCE_DIR_RESULT=$RESULT_SOURCE_DIR")
[[ -z ${GOOGLETEST_SOURCE_DIR:-} ]] || sources+=("-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$GOOGLETEST_SOURCE_DIR")

rm -rf "$work"
mkdir -p "$work"

# Installs the library and builds the consumer against it. $1: static or shared.
check() {
    local kind=$1 shared=OFF dir=$work/$1 program output
    [[ $kind == static ]] || shared=ON
    cmake -S "$root" -B "$dir/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=$shared -DMIETTE_BUILD_TESTS=OFF \
        -DMIETTE_WARNINGS_AS_ERRORS=ON -DCMAKE_INSTALL_PREFIX="$dir/prefix" ${sources[@]+"${sources[@]}"}
    cmake --build "$dir/build" --config Release --parallel "${JOBS:-3}"
    cmake --install "$dir/build" --config Release
    for file in include/miette/miette.hpp include/miette/export.hpp share/miette/modules/miette.cppm \
        share/miette/gdb/miette_printers.py; do
        [[ -f $dir/prefix/$file ]] || fail "the installed library has no $file"
    done
    # A program with hidden symbols must still find the types it shares with the library.
    cmake -S consumer -B "$dir/consumer" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$dir/prefix" \
        -DCMAKE_CXX_VISIBILITY_PRESET=hidden -DCMAKE_VISIBILITY_INLINES_HIDDEN=ON
    cmake --build "$dir/consumer" --config Release
    program=$(find "$dir/consumer" -type f \( -name miette-consumer -o -name miette-consumer.exe \) | head -1)
    local bin=$dir/prefix/bin # where Windows looks for the DLL
    [[ ${OS:-} != Windows_NT ]] || bin=$(cygpath -u "$bin") # without the colon of a drive
    output=$(PATH="$bin:$PATH" "$program" | tr -d '\r') || fail "the consumer failed with the $kind library"
    diff -u consumer/expected.txt <(printf '%s\n' "$output") || fail "the consumer prints something else with the $kind library"
}

tests() {
    cmake -S "$root" -B "$work/tests" -DCMAKE_BUILD_TYPE=Debug -DBUILD_SHARED_LIBS=ON -DMIETTE_BUILD_EXAMPLES=ON \
        -DMIETTE_WARNINGS_AS_ERRORS=ON ${sources[@]+"${sources[@]}"}
    cmake --build "$work/tests" --config Debug --parallel "${JOBS:-4}"
    ctest --test-dir "$work/tests" -C Debug --output-on-failure --parallel "${JOBS:-4}"
    # The examples use the shared library.
    local program name output
    for program in "$work"/tests/example_*; do
        name=${program##*/example_}
        [[ -x $program && ! -d $program ]] || continue
        output=$("$program" 2>&1 || true)
        output=${output//"$root/"/}
        [[ $output != "this compiler has no reflection" ]] || continue
        diff -u "examples/expected/$name.txt" <(printf '%s\n' "$output") || fail "the example $name prints something else"
    done
}

checks=("check static" "check shared")
[[ ${1:-} != --tests ]] || checks+=(tests)
status=0
jobs=()
for i in "${!checks[@]}"; do
    ${checks[i]} >"$work/$i.log" 2>&1 &
    jobs+=($!)
done
for i in "${!checks[@]}"; do
    if wait "${jobs[i]}"; then
        echo "ok: ${checks[i]}"
    else
        cat "$work/$i.log"
        echo "error: failed: ${checks[i]}" >&2
        status=1
    fi
done
((status == 0)) || exit 1
echo "cmake: ok"
