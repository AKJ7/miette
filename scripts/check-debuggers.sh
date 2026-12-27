#!/usr/bin/env bash
# Checks the debugger views, tools/gdb/miette_printers.py and tools/lldb/miette_formatters.py: builds
# tests/debuggers/printers.cpp, stops it in each debugger with one value of each kind in scope, and compares what is
# shown with tests/debuggers/printers.expected. LLDB shows children in another way than GDB, so only the summaries are
# compared there. A debugger that isn't installed is skipped.
#
#   scripts/check-debuggers.sh            with $CXX (default g++)
#
# $LLDB is LLDB's command (default lldb).

set -euo pipefail

cd "$(dirname "$0")/.."

lldb=${LLDB:-lldb}
if ! command -v gdb >/dev/null && ! command -v "$lldb" >/dev/null; then
    echo "neither gdb nor lldb found: skipped"
    exit 0
fi

out=target/debuggers
expected=tests/debuggers/printers.expected
result=$(scripts/dependency-dir.sh result)
rm -rf "$out"
mkdir -p "$out/include/miette" "$out/objects"
echo "#define MIETTE_EXPORT" >"$out/include/miette/export.hpp" # cx generates this header

# Without RTTI, which the views mustn't need.
flags=(-std=c++20 -g -O0 -fno-rtti -Iinclude -I"$out/include" -isystem "$result/include")
jobs=()
for source in src/*.cpp src/*/*.cpp tests/debuggers/printers.cpp; do
    "${CXX:-g++}" "${flags[@]}" -c "$source" -o "$out/objects/${source//\//_}.o" &
    jobs+=($!)
    ((${#jobs[@]} < 5)) || wait "${jobs[-5]}" # so that not all run at once
done
for job in "${jobs[@]}"; do wait "$job"; done
"${CXX:-g++}" "$out"/objects/*.o -o "$out/printers"

names=$(sed -n 's/^\([a-z_]*\) = .*/\1/p' "$expected")

# Compares $3, what the debugger $1 printed, with the file $2.
compare() {
    diff -u "$2" "$3" || {
        echo "error: the $1 views show something else" >&2
        exit 1
    }
    echo "$1 views: ok"
}

if command -v gdb >/dev/null; then
    commands=(-ex "source tools/gdb/miette_printers.py" -ex "set print static-members off" -ex "break inspect" -ex run -ex up)
    for name in $names; do
        commands+=(-ex "printf \"$name = \"" -ex "output $name" -ex "echo \\n")
    done
    gdb -nx -batch "${commands[@]}" "$out/printers" 2>"$out/gdb.log" | grep -E "^[a-z_]+ = " >"$out/gdb.actual" || true
    compare gdb "$expected" "$out/gdb.actual"
fi

if command -v "$lldb" >/dev/null; then
    sed 's/ = {.*//' "$expected" >"$out/lldb.expected"
    commands=(-o "command script import tools/lldb/miette_formatters.py" -o "breakpoint set -n inspect" -o run -o up)
    for name in $names; do
        commands+=(-o "script print('$name =', lldb.frame.FindVariable('$name').GetSummary())")
    done
    commands+=(-o "script print('children =', [c.GetName() for c in lldb.frame.FindVariable('with_source')])")
    "$lldb" --no-lldbinit --batch "${commands[@]}" "$out/printers" >"$out/lldb.log" 2>&1 || true
    grep -E "^[a-z_]+ = " "$out/lldb.log" >"$out/lldb.actual" || true
    echo "children = ['diagnostic', 'source_code']" >>"$out/lldb.expected"
    compare lldb "$out/lldb.expected" "$out/lldb.actual"
fi
