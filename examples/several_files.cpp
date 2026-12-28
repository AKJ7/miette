// Labels in several files: where something is used, and where it is declared.
//
//   cx run --example several_files

#include <string>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

const miette::NamedSource header("a.hpp", std::string("void connect(std::string host, int port);\n"));
const miette::NamedSource program("b.cpp", std::string("int main() {\n    connect(host);\n}\n"));

} // namespace

int main() {
    const miette::SourceSpan call(17, 7);
    const miette::SourceSpan declaration(5, 7);
    example::print(miette::make_diagnostic("`connect` takes 2 arguments, but 1 was given")
                       .with_source_code(program)
                       .with_label(miette::LabeledSpan::at(call, "1 argument"))
                       .and_label(miette::LabeledSpan::at(declaration, "declared here").in(header)));
}
