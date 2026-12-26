#!/usr/bin/env bash
# Checks what the test suite can't:
#
#   1. each public header compiles on its own, warning-free;
#   2. the library and tests/headers/smoke.cpp build and run in C++20 and C++23, also with
#      -fno-exceptions -fno-rtti;
#   3. misuse fails to compile, with the message that explains it.
#
#   scripts/check-headers.sh      with $CXX (default g++); $RESULT_INCLUDE is the include directory
#                                 of the `result` package (default ../result/include)

set -euo pipefail

cd "$(dirname "$0")/.."

cxx=${CXX:-g++}
out=target/headers
include=(-Iinclude -I"$out/include" -isystem "${RESULT_INCLUDE:-../result/include}")
warn=(-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror)
fail() {
    echo "error: $*" >&2
    exit 1
}

# cx generates this header; a static library needs only the empty macro.
mkdir -p "$out/include/miette"
echo "#define MIETTE_EXPORT" >"$out/include/miette/export.hpp"

echo "== each header on its own ($cxx)"
for header in include/miette/*.hpp; do
    for std in c++20 c++23; do
        echo "#include <miette/$(basename "$header")>" |
            "$cxx" -std=$std "${include[@]}" "${warn[@]}" -x c++ -fsyntax-only - ||
            fail "$header doesn't compile on its own with -std=$std"
    done
done

echo "== smoke test in each configuration"
for config in "c++20" "c++23" "c++20 -fno-exceptions -fno-rtti" "c++23 -fno-exceptions -fno-rtti"; do
    # shellcheck disable=SC2086
    "$cxx" -std=$config "${include[@]}" "${warn[@]}" src/*.cpp src/*/*.cpp tests/headers/smoke.cpp -o "$out/smoke" ||
        fail "the smoke test doesn't build with -std=$config"
    "$out/smoke" || fail "the smoke test failed with -std=$config"
    echo "ok: -std=$config"
done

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
# A diagnostic with `$2` as an extra member, checked with MIETTE_CHECK_DIAGNOSTIC.
misused_member() {
    misuse "$1" "struct D { std::string message() const { return {}; } $2 }; MIETTE_CHECK_DIAGNOSTIC(D);"
}
misuse "a diagnostic needs a message()" "struct D {}; MIETTE_CHECK_DIAGNOSTIC(D);"
misuse "message() must be const" "struct D { std::string message() { return {}; } }; MIETTE_CHECK_DIAGNOSTIC(D);"
misused_member "code must be a string" "struct C {}; C code() const { return {}; }"
misused_member "code() must be const" "std::string code() { return {}; }"
misused_member "severity must be a miette::Severity" "int severity() const { return 1; }"
misused_member "help must be a string" "std::vector<miette::NamedSource> help;"
misused_member "url must be a string" "void url() const {}"
misused_member "source_code must be a pointer or a reference" "miette::NamedSource source_code() const { return {\"\", \"\"}; }"
misused_member "src must be a miette::SourceCode" "std::string src;"
misused_member "labels() must return a range of miette::LabeledSpan" "int labels() const { return 1; }"
misused_member "labels must be a member function" "std::vector<miette::LabeledSpan> labels;"
misused_member "related() must return a range of diagnostics" "std::vector<int> related() const { return {}; }"
misused_member "diagnostic_source() must return a pointer or a reference" \
    "miette::MietteDiagnostic diagnostic_source() const { return miette::MietteDiagnostic(\"\"); }"
misused_member "source() must return a pointer or a reference" "std::string source() const { return {}; }"
# The same without the check, where the diagnostic is used.
misuse "labels() must return a range of miette::LabeledSpan" \
    "struct D { std::string message() const { return {}; } int labels() const { return 1; } };
     void use(miette::DiagnosticRef); void f() { use(D{}); }"
misuse "MIETTE_LABELS: every member must be a Label" \
    "struct D { int span; MIETTE_LABELS(span) }; void f() { static_cast<void>(D{}.labels()); }"
# Format strings are checked at compile time.
misuse "error" 'auto f() { return miette::make_diagnostic("{} {}", 1); }'
misuse "error" 'auto f() { return MIETTE_DIAGNOSTIC(code = "c", "{} {}", 1); }'
misuse "error" 'auto f() { return miette::report("{} {}", 1); }'
misuse "error" 'miette::Result<int> f() { MIETTE_BAIL("{} {}", 1); }'
# What a report can't be made from, or to.
misuse "error" 'struct Opaque {}; miette::Report f() { return miette::into_diagnostic(Opaque{}); }'
misuse "error" 'miette::Report f(miette::DiagnosticRef d) { return d; }'
misuse "error" 'result::Error f(miette::Report r) { return r; }'
misuse "error" 'miette::Report f(miette::DiagnosticRef d) { return miette::into_diagnostic(d); }'
misuse "error" 'miette::Result<int> g(); result::Result<int> f() { RESULT_TRY_ASSIGN(int i, g()); return result::Ok(i); }'
# What a report can't be formatted with.
misuse "error" 'std::string f(const miette::Report& r) { return std::format("{:>10}", r); }'
misuse "error" 'std::string f(const miette::Report& r) { return std::format("{:##}", r); }'
misuse "are option names here" 'auto f(int code) { return MIETTE_DIAGNOSTIC("exit code {}", code); }'
echo "ok"

echo "headers: ok"
