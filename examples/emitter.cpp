// Many diagnostics in one run, like a compiler or a linter.
//
//   cx run --example emitter

#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <miette/emitter.hpp>
#include <miette/miette.hpp>

namespace {

// Checks one file, and reports everything it finds.
void lint(miette::Emitter& emitter, const std::string& name, const std::string& text) {
    const miette::NamedSource source(name, text);
    if (const std::size_t at = text.find('\t'); at != std::string::npos) {
        emitter.emit(miette::make_diagnostic("a tab")
                         .with_code("lint::tab")
                         .with_severity(miette::Severity::Warning)
                         .with_label(miette::LabeledSpan::at({at, 1}, "use spaces"))
                         .with_source_code(source));
    }
    if (const std::size_t at = text.find("= ="); at != std::string::npos) {
        emitter.emit(miette::make_diagnostic("`=` twice")
                         .with_code("lint::equals")
                         .with_label(miette::LabeledSpan::at({at, 3}, "remove one"))
                         .with_source_code(source));
    }
}

miette::Result<> check_all(miette::EmitterOpts options) {
    miette::Emitter emitter(std::move(options));
    lint(emitter, "a.toml", "x = = 1\n");
    lint(emitter, "b.toml", "y =\t2\n");
    return emitter.finish(); // prints the summary; an error if there was one
}

void print(std::string_view text) { std::cout << text; }

// The same output on every terminal, for the documentation. A program doesn't need this.
const auto hook = miette::set_hook([](miette::DiagnosticRef) {
    return std::make_unique<miette::MietteHandler>(
        miette::MietteHandlerOpts().color(false).unicode(true).terminal_links(false).width(80).force_graphical(true).build());
});

} // namespace

int main() {
    // Without `output`, it is standard error.
    const auto human = check_all(miette::EmitterOpts().max_errors(20).output(print));
    std::cout << '\n';

    // For the problem matchers of editors, and for programs.
    const auto lines = check_all(miette::EmitterOpts().format(miette::Format::Short).output(print));
    std::cout << '\n';
    const auto json = check_all(miette::EmitterOpts().format(miette::Format::Json).output(print));
    std::cout << '\n';

    // For GitHub code scanning and other viewers of SARIF.
    const auto sarif =
        check_all(miette::EmitterOpts().format(miette::Format::Sarif).tool("mylint", "1.2.0").output(print));

    return human.is_err() && lines.is_err() && json.is_err() && sarif.is_err() ? 0 : 1;
}
