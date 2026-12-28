#!/usr/bin/env bash
# Checks modules/miette.cppm: generates a small cx project in target/module-check that has the module, and that of
# the `result` package, in its src/, uses the library through `import miette;`, and runs.
# Needs what cx needs for modules (CMake 3.28+ and Ninja), and Clang 20+ or GCC 15+.
#
#   scripts/check-module.sh            with $CXX

set -euo pipefail

cd "$(dirname "$0")/.."
root=$PWD
result=$(scripts/dependency-dir.sh result)
dir=target/module-check
rm -rf "$dir"
mkdir -p "$dir/src"

{
    cat <<TOML
[package]
name = "miette-module-check"
version = "0.0.0"
language = "c++"
standard = 20

[dependencies]
miette = { path = "$root" }
TOML
    grep '^result = ' cx.toml
} >"$dir/cx.toml"

cp modules/miette.cppm "$result/modules/result.cppm" "$dir/src/"

cat >"$dir/src/main.cpp" <<'CPP'
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <vector>

import miette;
#include <result/macros.hpp>

namespace {

struct BadVersion {
    static constexpr std::string_view code = "manifest::bad_version";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::vector<miette::Fix> fixes() const { return {miette::Fix("quote it").insert(10, "\"").insert(13, "\"")}; }
    std::string message() const { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

miette::Result<int> parse(const std::string& text) {
    if (text.empty()) {
        return miette::Err(miette::report({.code = "manifest::empty"}, "the {} is empty", "manifest"));
    }
    if (const auto at = text.find("1.0"); at != std::string::npos) {
        return miette::Err(BadVersion{miette::NamedSource("cx.toml", text), {at, 3}});
    }
    return miette::Ok(static_cast<int>(text.size()));
}

miette::Result<int> load(const std::string& text) {
    RESULT_TRY_ASSIGN(const int size, parse(text).context("failed to load"));
    return miette::Ok(2 * size);
}

miette::Result<> denied() {
    RESULT_TRY_VOID(result::Result<void, std::error_code>(result::Err(std::make_error_code(std::errc::permission_denied))));
    return miette::Ok();
}

constexpr std::string_view expected = R"(manifest::bad_version

  × failed to load
  ╰─▶ the version must be a string
   ╭─[cx.toml:1:11]
 1 │ version = 1.0
   ·           ─┬─
   ·            ╰── this is a number
   ╰────
  fix: quote it
   1 - version = 1.0
   1 + version = "1.0"
)";

} // namespace

int main() {
    const miette::GraphicalReportHandler handler(miette::GraphicalTheme::unicode_nocolor());
    const miette::Report report = load("version = 1.0").unwrap_err();
    std::string drawn;
    handler.debug(report.diagnostic(), drawn);
    std::puts(drawn.c_str());

    const std::unordered_set<miette::SourceSpan> spans{{1, 2}, {1, 2}};
    const std::string text =
        std::format("{}; {}; {}; {}; {}; {}", load("abc").unwrap(), parse("").unwrap_err(), report.is<BadVersion>(),
                    denied().unwrap_err().code().value_or("no code"), spans.size(),
                    miette::report({.help = "try again"}, "no answer from {}", "host").help().value_or("no help"));
    std::puts(text.c_str());
    return drawn == expected && text == "6; the manifest is empty; true; generic::13; 1; try again" ? 0 : 1;
}
CPP

(cd "$dir" && cx run -q) || {
    echo "error: the program that uses the module doesn't build, or prints something else" >&2
    exit 1
}
echo "module: ok"
