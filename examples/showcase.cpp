// The pictures in the README: reports in color. scripts/gen-showcase.py draws them from what this prints.
//
//   cx run --example showcase

#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>

#include <miette/miette.hpp>

namespace {

// Prints a report in color, whatever the terminal is, under the name of its picture.
void show(std::string_view name, miette::DiagnosticRef d) {
    std::string text;
    miette::GraphicalReportHandler(miette::GraphicalTheme::unicode())
        .with_syntax_highlighting(miette::SyntaxHighlighter())
        .with_width(80)
        .with_links(false)
        .render_report(text, d);
    std::cout << "== " << name << '\n' << text << '\n';
}

// The place of `word` in `text`, after `from`.
miette::SourceSpan find(std::string_view text, std::string_view word, std::size_t from = 0) {
    return {text.find(word, from), word.size()};
}

void labels() {
    const std::string text = "void start(Config config) {\n"
                             "    auto server = Server(std::move(config));\n"
                             "    log(\"listening on {}\", config.port);\n"
                             "}\n";
    show("labels", miette::make_diagnostic("`{}` is used after it was moved", "config")
                       .with_code("lint::use_after_move")
                       .with_help("read the port before the move, or ask the server for it")
                       .with_source_code(miette::NamedSource("server.cpp", text))
                       .with_label(miette::LabeledSpan::at({text.find("config)"), 6}, "declared here"))
                       .and_label(miette::LabeledSpan::at(find(text, "std::move(config)"), "moved here"))
                       .and_label(miette::LabeledSpan::at(find(text, "config.port"), "used here")));
}

void files() {
    const std::string header = "void connect(std::string host, int port);\n";
    const std::string program = "int main() {\n    connect(\"localhost\");\n}\n";
    const miette::NamedSource declared("network.hpp", header);
    show("files",
         miette::make_diagnostic("`connect` takes 2 arguments, but 1 was given")
             .with_code("call::arguments")
             .with_source_code(miette::NamedSource("main.cpp", program))
             .with_label(miette::LabeledSpan::at(find(program, "connect"), "1 argument"))
             .and_label(miette::LabeledSpan::at(find(header, "int port"), "this one is missing").in(declared)));
}

void fixes() {
    const std::string text = "[package]\nname = \"demo\"\nstandrad = 20\n";
    const miette::SourceSpan key = find(text, "standrad");
    show("fixes", miette::make_diagnostic("unknown field `{}`", "standrad")
                      .with_code("manifest::unknown_field")
                      .with_severity(miette::Severity::Warning)
                      .with_source_code(miette::NamedSource("cx.toml", text))
                      .with_label(miette::LabeledSpan::at(key, "not a field"))
                      .with_fix(miette::Fix("use `standard`").replace(key, "standard")));
}

void causes() {
    const std::string text = "{\n  \"host\": \"localhost\",\n  \"port\": 80800\n}\n";
    show("causes", miette::report({.code = "config::port",
                                   .help = "use a port from 1 to 65535",
                                   .labels = {miette::LabeledSpan::at(find(text, "80800"), "too large")}},
                                  "port {} is out of range", 80800)
                       .with_source_code(miette::NamedSource("server.json", text))
                       .wrap_err("failed to read the configuration")
                       .wrap_err("the server didn't start"));
}

} // namespace

int main() {
    labels();
    files();
    fixes();
    causes();
}
