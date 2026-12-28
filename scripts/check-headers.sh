#!/usr/bin/env bash
# Checks what the test suite can't:
#
#   1. each public header compiles on its own, warning-free;
#   2. the library and tests/headers/smoke.cpp build and run in C++20 and C++23, also with
#      -fno-exceptions -fno-rtti;
#   3. a panic is printed, and ends the program with or without exceptions;
#   4. a program with <miette/backtrace.hpp> has backtraces, where the standard library has std::stacktrace;
#   5. misuse fails to compile, with the message that explains it;
#   6. what including a header costs: the preprocessed size of this library's own code stays within 10% of
#      scripts/include-budget.txt. `--update-budget` records the current sizes.
#
#   scripts/check-headers.sh [--update-budget]
#
# Uses $CXX (default g++) with $CXXFLAGS (such as -stdlib=libc++); $RESULT_INCLUDE is the include directory of the
# `result` package (default: the one of the version in cx.toml, which cx fetches). <miette/testing.hpp> is compiled with the
# GoogleTest of the tests, and left out where cx can't fetch it.

set -euo pipefail

cd "$(dirname "$0")/.."

cxx=${CXX:-g++}
read -ra cxxflags <<<"${CXXFLAGS:-}"
out=target/headers
if [[ -z ${RESULT_INCLUDE:-} ]]; then
    RESULT_INCLUDE=$(scripts/dependency-dir.sh result)/include
fi
include=("${cxxflags[@]}" -I"$PWD/include" -I"$PWD/$out/include" -isystem "$(realpath "$RESULT_INCLUDE")")
warn=(-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
fail() {
    echo "error: $*" >&2
    exit 1
}

# cx generates this header; a static library needs only the empty macro.
mkdir -p "$out/include/miette"
echo "#define MIETTE_EXPORT" >"$out/include/miette/export.hpp"

gtest=()
if dir=$(scripts/dependency-dir.sh googletest 2>/dev/null); then
    gtest=(-isystem "$dir/googletest/include" -isystem "$dir/googlemock/include")
fi

echo "== each header on its own ($cxx)"
check_header() {
    echo "#include <miette/$(basename "$1")>" |
        "$cxx" -std="$2" "${include[@]}" "${gtest[@]}" "${warn[@]}" -x c++ -fsyntax-only - ||
        fail "$1 doesn't compile on its own with -std=$2"
}
for std in c++20 c++23; do
    jobs=()
    for header in include/miette/*.hpp; do
        if [[ $header == */testing.hpp && ${#gtest[@]} == 0 ]]; then
            echo "skipped: $header needs GoogleTest"
            continue
        fi
        check_header "$header" $std &
        jobs+=($!)
        ((${#jobs[@]} % 6)) || wait "${jobs[-6]}" # so that not all run at once
    done
    for job in "${jobs[@]}"; do wait "$job"; done
done

echo "== smoke test in each configuration"
check_config() {
    local config=$1 dir=$2 output status=0
    local root=$PWD
    rm -rf "$dir" && mkdir -p "$dir/objects" "$dir/panic"
    # shellcheck disable=SC2086
    (cd "$dir/objects" && "$cxx" -std=$config "${include[@]}" "${warn[@]}" -c "$root"/src/*.cpp "$root"/src/*/*.cpp) ||
        fail "the library doesn't build with -std=$config"
    # shellcheck disable=SC2086
    "$cxx" -std=$config "${include[@]}" "${warn[@]}" "$dir"/objects/*.o tests/headers/smoke.cpp -o "$dir/smoke" ||
        fail "the smoke test doesn't build with -std=$config"
    "$dir/smoke" || fail "the smoke test failed with -std=$config"
    # shellcheck disable=SC2086
    "$cxx" -std=$config "${include[@]}" "${warn[@]}" "$dir"/objects/*.o tests/headers/panic.cpp -o "$dir/panic/panic" ||
        fail "the panic test doesn't build with -std=$config"
    output=$(cd "$dir/panic" && NO_COLOR=1 "$root/$dir/panic/panic" 2>&1) || status=$?
    ((status == 134)) || fail "a panic ended the program with the status $status with -std=$config"
    [[ $output == *"Main thread panicked."*"tests/headers/panic.cpp:"*"the disk is full"* ]] ||
        fail "a panic printed something else with -std=$config: $output"
    echo "ok: -std=$config"
}
jobs=()
for config in "c++20" "c++23" "c++20 -fno-exceptions -fno-rtti" "c++23 -fno-exceptions -fno-rtti"; do
    check_config "$config" "$out/config${#jobs[@]}" &
    jobs+=($!)
done
for job in "${jobs[@]}"; do wait "$job"; done

echo "== backtraces"
# The library of the C++20 configuration, with a program that has std::stacktrace: this is how cx builds them.
stacktrace=
for library in "" -lstdc++exp -lstdc++_libbacktrace; do
    # shellcheck disable=SC2086
    if "$cxx" -std=c++23 -g "${include[@]}" "${warn[@]}" -DREQUIRE_STACKTRACE tests/headers/backtrace.cpp \
        "$out"/config0/objects/*.o $library -o "$out/backtrace" 2>/dev/null; then
        stacktrace=yes
        break
    fi
done
if [[ -n $stacktrace ]]; then
    output=$(NO_COLOR=1 MIETTE_BACKTRACE=1 "$out/backtrace") || fail "the backtrace test failed: $output"
    [[ $output == *"0: made_here("* && $output == *": main"* ]] || fail "the backtrace is something else: $output"
    [[ $output != *"miette::"* && $output != *"libc_start"* ]] || fail "the backtrace has too much: $output"
    output=$(NO_COLOR=1 MIETTE_BACKTRACE=full "$out/backtrace") || fail "the full backtrace test failed: $output"
    [[ $output == *"miette::"* ]] || fail "the full backtrace has too little: $output"
    output=$(env -u MIETTE_BACKTRACE -u RUST_BACKTRACE NO_COLOR=1 "$out/backtrace")
    [[ $output != *"Backtrace:"* ]] || fail "there is a backtrace nobody asked for: $output"
    echo "ok"
else
    echo "skipped: no std::stacktrace"
fi

echo "== misuse"
# Compiles `$2`, which must fail with the message `$1`.
misuse() {
    local expected=$1 code=$2 output
    if output=$(printf '#include <miette/miette.hpp>\n#include <string>\n%s\n' "$code" |
        "$cxx" -std=c++20 "${include[@]}" -x c++ -fsyntax-only - 2>&1); then
        fail "this misuse compiled: $code"
    fi
    grep -qF -- "$expected" <<<"$output" || fail "the message for \`$code\` is missing \`$expected\`: $output"
}
# A diagnostic with `$2` as an extra member, checked with check_diagnostic.
misused_member() {
    misuse "$1" "struct D { std::string message() const { return {}; } $2 }; static_assert(miette::check_diagnostic<D>());"
}
misuse "a diagnostic needs a message()" "struct D {}; static_assert(miette::check_diagnostic<D>());"
misuse "message() must be const" "struct D { std::string message() { return {}; } }; static_assert(miette::check_diagnostic<D>());"
misused_member "code must be a string" "struct C {}; C code() const { return {}; }"
misused_member "code() must be const" "std::string code() { return {}; }"
misused_member "severity must be a miette::Severity" "int severity() const { return 1; }"
misused_member "help must be a string" "std::vector<miette::NamedSource> help;"
misused_member "url must be a string" "void url() const {}"
misused_member "source_code must be a pointer or a reference" "miette::NamedSource source_code() const { return {\"\", \"\"}; }"
misused_member "src must be a miette::SourceCode" "std::string src;"
misused_member "labels() must return a range of miette::LabeledSpan" "int labels() const { return 1; }"
misused_member "labels must be a member function" "std::vector<miette::LabeledSpan> labels;"
misused_member "fixes() must return a range of miette::Fix" "std::string fixes() const { return {}; }"
misused_member "related() must return a range of diagnostics" "std::vector<int> related() const { return {}; }"
misused_member "diagnostic_source() must return a pointer or a reference" \
    "miette::MietteDiagnostic diagnostic_source() const { return miette::MietteDiagnostic(\"\"); }"
misused_member "exit_code() must return an int" "std::string exit_code() const { return {}; }"
misused_member "exit_code() must be const" "int exit_code() { return 1; }"
misused_member "source() must return a pointer or a reference" "std::string source() const { return {}; }"
# The same without the check, where the diagnostic is used.
misuse "labels() must return a range of miette::LabeledSpan" \
    "struct D { std::string message() const { return {}; } int labels() const { return 1; } };
     void use(miette::DiagnosticRef); void f() { use(D{}); }"
misuse "MIETTE_LABELS: every member must be a Label" \
    "struct D { int span; MIETTE_LABELS(span) }; void f() { static_cast<void>(D{}.labels()); }"
# Format strings are checked at compile time.
misuse "error" 'auto f() { return miette::make_diagnostic("{} {}", 1); }'
misuse "error" 'auto f() { return miette::report("{} {}", 1); }'
misuse "error" 'auto f() { return miette::report({.code = "c"}, "{} {}", 1); }'
misuse "error" 'miette::Result<int> f() { MIETTE_BAIL("{} {}", 1); }'
misuse "error" 'miette::Result<int> f() { MIETTE_BAIL(code = "c", "{} {}", 1); }'
# What a report can't be made from, or to.
misuse "error" 'struct Opaque {}; miette::Report f() { return miette::into_diagnostic(Opaque{}); }'
misuse "error" 'miette::Report f(miette::DiagnosticRef d) { return d; }'
misuse "error" 'result::Error f(miette::Report r) { return r; }'
misuse "error" 'miette::Report f(miette::DiagnosticRef d) { return miette::into_diagnostic(d); }'
misuse "error" 'miette::Result<int> g(); result::Result<int> f() { RESULT_TRY_ASSIGN(int i, g()); return result::Ok(i); }'
# What a report can't be formatted with.
misuse "error" 'std::string f(const miette::Report& r) { return std::format("{:>10}", r); }'
misuse "error" 'std::string f(const miette::Report& r) { return std::format("{:##}", r); }'
misuse "are option names here" 'miette::Result<int> f(int code) { MIETTE_BAIL("exit code {}", code); }'
# Annotations, for a compiler that has reflection.
if echo '#include <miette/derive.hpp>
static_assert(MIETTE_HAS_DERIVE);' | "$cxx" -std=c++26 -freflection "${include[@]}" "${warn[@]}" -x c++ -fsyntax-only - 2>/dev/null; then
    misused_annotation() {
        local expected=$1 code="struct $2; void use(miette::DiagnosticRef); void f() { use(D{}); }" output
        if output=$(printf '#include <miette/miette.hpp>\n#include <miette/derive.hpp>\nnamespace derive = miette::derive;\n%s\n' "$code" |
            "$cxx" -std=c++26 -freflection "${include[@]}" -x c++ -fsyntax-only - 2>&1); then
            fail "this misuse compiled: $code"
        fi
        grep -qF -- "$expected" <<<"$output" || fail "the message for \`$code\` is missing \`$expected\`: $output"
    }
    misused_annotation "has no member \`nope\`" '[[=derive::message("x {nope}")]] D { int a; }'
    misused_annotation "isn't closed" '[[=derive::message("x {a")]] D { int a; }'
    misused_annotation "annotated with \`label\` must be" '[[=derive::message("x")]] D { [[=derive::label("l")]] int a; }'
    misused_annotation "must have one member" '[[=derive::transparent]] D { int a; int b; }'
    misused_annotation "only one member" \
        '[[=derive::message("x")]] D { [[=derive::help]] int a; [[=derive::help]] int b; }'
fi
echo "ok"

echo "== include cost"
budget=scripts/include-budget.txt
sizes=()
for header in diagnostic.hpp report.hpp interop.hpp graphical.hpp miette.hpp; do
    # Only this library's lines count, from the preprocessor's line markers, so the size doesn't depend on the
    # standard library.
    bytes=$(echo "#include <miette/$header>" | "$cxx" -std=c++20 "${include[@]}" -x c++ -E - |
        awk '/^# [0-9]+ "/ { ours = index($3, "include/miette/") > 0; next } ours { n += length($0) + 1 } END { print n + 0 }')
    sizes+=("$header|$bytes")
    [[ ${1:-} == --update-budget ]] && continue
    limit=$(grep -F "$header|" "$budget" | cut -d'|' -f2 || true)
    [[ -n $limit ]] || fail "no budget for $header in $budget: run with --update-budget"
    echo "$header: $bytes bytes (budget $limit)"
    ((bytes <= limit + limit / 10)) || fail "including <miette/$header> grew past its budget"
done
if [[ ${1:-} == --update-budget ]]; then
    {
        echo "# The preprocessed size in bytes of this library's own code in each header (scripts/check-headers.sh)."
        echo "# The check allows 10% more; record new sizes with scripts/check-headers.sh --update-budget."
        printf '%s\n' "${sizes[@]}"
    } | tee "$budget"
fi

echo "headers: ok"
