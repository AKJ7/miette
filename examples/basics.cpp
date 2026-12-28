// The basics: a type that is a diagnostic, one built on the spot, and reading their parts.
//
//   cx run --example basics

#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

// Any type with a message() is a diagnostic. The other parts are optional.
struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";
    static constexpr std::string_view help = "quote it: version = \"1.0\"";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::string message() const { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

// A function that takes any diagnostic.
void log(miette::DiagnosticRef d) { std::cout << d.code().value_or("no code") << ": " << d.message() << '\n'; }

} // namespace

int main() {
    const std::string text = "name = \"demo\"\nversion = 1.0\n";
    const BadVersion bad_version{miette::NamedSource("cx.toml", text), {text.find("1.0"), 3}};

    // Or build one on the spot.
    const std::string key = "authors";
    const auto eof = miette::make_diagnostic("unexpected end of input after `{}`", key)
                     .with_code("parse::eof")
                     .with_help("add a `]`");

    log(bad_version);
    log(eof);
    log(std::runtime_error("exceptions are diagnostics too"));

    std::cout << '\n';
    example::print(bad_version);
}
