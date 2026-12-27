// Diagnostics from annotations, like Rust's #[derive(Diagnostic)]. It needs a compiler with the reflection of C++26:
//
//   CXX=g++-16 cx run --profile cxx26 --example derive

#include <format>
#include <iostream>
#include <string>

#include <miette/derive.hpp>
#include <miette/miette.hpp>

#include "support/print.hpp"

#if MIETTE_HAS_DERIVE

namespace {

namespace derive = miette::derive;

struct [[=derive::diagnostic{.code = "manifest::unknown_key",
                             .help = "remove `{key}`, or check the spelling",
                             .url = "https://example.org/errors/{code}",
                             .severity = miette::Severity::Warning}]]
       [[=derive::message("unknown key `{key}`")]] UnknownKey {
    std::string key;
    [[=derive::source_code]] miette::NamedSource src;
    [[=derive::label("not one of the {known} known keys")]] miette::SourceSpan span;
    int known;
};

// A diagnostic with a cause that is shown in full.
struct [[=derive::message("cannot load the manifest")]] LoadFailed {
    [[=derive::diagnostic_source]] UnknownKey cause;
};

// Only a message: a plain error, which can be formatted.
struct [[=derive::message("port {port:05} is taken")]] PortTaken {
    int port;
};

} // namespace

int main() {
    const UnknownKey unknown{"nmae", miette::NamedSource("cx.toml", "nmae = \"demo\"\n"), {0, 4}, 12};
    example::print(unknown);
    example::print(LoadFailed{unknown});
    std::cout << std::format("{}", PortTaken{80}) << '\n';
}

#else

int main() { std::cout << "this compiler has no reflection\n"; }

#endif
