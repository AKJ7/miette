// Suggested fixes: offering one, showing it, and applying all of a run, as an option `--fix` does.
//
//   cx run --example fixes

#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include <miette/emitter.hpp>
#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

struct UnknownField {
    std::string field;
    std::string similar;

    miette::NamedSource src;
    miette::Label<"unknown field"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::string message() const { return "unknown field `" + field + "`"; }
    std::vector<miette::Fix> fixes() const {
        return {miette::Fix("use `" + similar + "`").replace(span, similar)};
    }
};
static_assert(miette::check_diagnostic<UnknownField>());

const std::string text = "name = \"demo\"\nstandrad = 20\nversion = 1.0\n";
const miette::NamedSource source("cx.toml", text);

// Finds what is wrong with the file.
void check(miette::Emitter& emitter) {
    const std::size_t field = text.find("standrad");
    emitter.emit(UnknownField{"standrad", "standard", source, {field, 8}});

    const std::size_t version = text.find("1.0");
    emitter.emit(miette::make_diagnostic("the version must be a string")
                     .with_source_code(source)
                     .with_label(miette::LabeledSpan::at({version, 3}, "this is a number"))
                     .with_fix(miette::Fix("quote it").insert(version, "\"").insert(version + 3, "\"")));

    // Only a guess: it is shown, but not applied without being asked for.
    emitter.emit(miette::make_diagnostic("the name is that of an example")
                     .with_severity(miette::Severity::Warning)
                     .with_source_code(source)
                     .with_label(miette::LabeledSpan::at({8, 4}, "here"))
                     .with_fix(miette::Fix("remove the line").remove({0, 14}).maybe_incorrect()));
}

} // namespace

int main() {
    example::print(UnknownField{"standrad", "standard", source, {text.find("standrad"), 8}});

    miette::Emitter emitter(miette::EmitterOpts().format(miette::Format::Short).output([](std::string_view line) {
        std::cout << line;
    }));
    check(emitter);

    // With --fix. A real program reads each file, and writes it.
    for (const miette::SourceFixes& file : emitter.take_fixes()) {
        const miette::FixedText fixed = miette::apply_compatible_fixes(text, file.fixes);
        std::cout << "fixed " << fixed.applied << " problems in " << file.source << ":\n\n" << fixed.text;
    }
    return emitter.finish().is_err() ? 0 : 1;
}
