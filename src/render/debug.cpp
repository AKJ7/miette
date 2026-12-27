/**
 * @file debug.cpp
 * @brief `DebugReportHandler`. The output is that of Rust's miette 7.6.0, without its note about a missing feature,
 * and with the cause written like the diagnostic itself.
 */
#include <miette/debug.hpp>

#include <optional>
#include <string_view>
#include <vector>

#include "../unicode/text.hpp"
#include "common.hpp"

namespace miette {
namespace {

/** @brief The labels as Rust's `{:?}` writes them. */
std::string describe_labels(const std::vector<LabeledSpan>& labels) {
    std::string text = "[";
    for (const LabeledSpan& label : labels) {
        text += text.size() == 1 ? "LabeledSpan { label: " : ", LabeledSpan { label: ";
        if (label.label().has_value()) {
            text += "Some(";
            rendering::append_quoted(text, *label.label());
            text += ')';
        } else {
            text += "None";
        }
        text += ", span: SourceSpan { offset: SourceOffset(" + std::to_string(label.offset()) +
                "), length: " + std::to_string(label.len()) + " }, primary: " + (label.primary() ? "true" : "false");
        if (label.source_code() != nullptr) {
            text += ", source_code: ";
            rendering::append_quoted(text, rendering::name_of(*label.source_code(), label.inner()).value_or(""));
        }
        text += " }";
    }
    return text + ']';
}

/** @brief Appends a diagnostic as a struct. */
void append_struct(std::string& out, const rendering::Level& level, DiagnosticRef d) {
    const auto field = [&out](std::string_view name, const std::optional<std::string>& value) {
        if (value.has_value()) {
            out += ", ";
            out += name;
            out += ": ";
            rendering::append_quoted(out, *value);
        }
    };
    const Severity severity = d.severity();
    out += "Diagnostic { message: ";
    rendering::append_quoted(out, d.message());
    field("code", d.code());
    field("severity", severity == Severity::Advice ? "Advice" : severity == Severity::Warning ? "Warning" : "Error");
    field("url", d.url());
    field("help", d.help());
    if (const std::vector<LabeledSpan> labels = d.labels(); !labels.empty()) {
        field("labels", describe_labels(labels));
    }
    if (const std::vector<Fix> fixes = d.fixes(); !fixes.empty()) {
        std::string_view separator = ", fixes: [";
        for (const Fix& fix : fixes) {
            out += separator;
            rendering::append_quoted(out, fix.message());
            separator = ", ";
        }
        out += ']';
    }
    if (const std::optional<DiagnosticRef> cause = d.diagnostic_source(); cause.has_value() && level.admits(*cause)) {
        out += ", caused by: ";
        append_struct(out, rendering::Level(*cause, level), *cause);
    }
    out += " }";
}

} // namespace

void DebugReportHandler::render_report(std::string& out, DiagnosticRef diagnostic) const {
    std::string text;
    append_struct(text, rendering::Level(diagnostic), diagnostic);
    out += unicode::to_valid(text) + '\n';
}

void DebugReportHandler::debug(DiagnosticRef diagnostic, std::string& out) const { render_report(out, diagnostic); }

} // namespace miette
