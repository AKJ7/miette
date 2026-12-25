// Prints a diagnostic as plain text. The library doesn't render diagnostics yet, so the examples do it
// themselves; it also shows how to read every part of one.
#pragma once

#include <iostream>
#include <optional>
#include <string>
#include <string_view>

#include <miette/miette.hpp>

namespace example {

/** @brief The word a message starts with. */
inline std::string_view severity_name(miette::Severity severity) {
    switch (severity) {
    case miette::Severity::Advice:
        return "advice";
    case miette::Severity::Warning:
        return "warning";
    case miette::Severity::Error:
        break;
    }
    return "error";
}

/** @brief Prints where a label is, the source it covers and its text. */
inline void print_label(const miette::SourceCode& source, const miette::LabeledSpan& label, std::string_view indent) {
    const auto contents = source.read_span(label.inner(), 0, 0);
    if (contents.is_err()) {
        return; // the span isn't in the source: show the rest
    }
    const miette::SpanContents& found = **contents;
    // Lines and columns are counted from 0.
    std::cout << indent << "  at " << found.name().value_or("<source>") << ':' << found.line() + 1 << ':'
              << found.column() + 1 << ": `" << found.data() << '`';
    if (label.label().has_value()) {
        std::cout << " - " << *label.label();
    }
    std::cout << '\n';
}

/** @brief Prints a diagnostic of any type, with its causes and the diagnostics related to it. */
inline void print(miette::DiagnosticRef d, const std::string& indent = "") {
    std::cout << indent << severity_name(d.severity());
    if (const std::optional<std::string> code = d.code()) {
        std::cout << '[' << *code << ']';
    }
    std::cout << ": " << d.message() << '\n';

    for (std::optional<miette::DiagnosticRef> cause = d.source(); cause.has_value(); cause = cause->source()) {
        std::cout << indent << "  caused by: " << cause->message() << '\n';
    }
    if (const miette::SourceCode* source = d.source_code()) {
        for (const miette::LabeledSpan& label : d.labels()) {
            print_label(*source, label, indent);
        }
    }
    if (const std::optional<std::string> help = d.help()) {
        std::cout << indent << "  help: " << *help << '\n';
    }
    if (const std::optional<std::string> url = d.url()) {
        std::cout << indent << "  see: " << *url << '\n';
    }
    d.for_each_related([&](miette::DiagnosticRef related) { print(related, indent + "  "); });
}

} // namespace example
