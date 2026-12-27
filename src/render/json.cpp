/**
 * @file json.cpp
 * @brief `JsonReportHandler`: a port of Rust's miette 7.6.0, src/handlers/json.rs, under the Apache License 2.0
 * (LICENSE-miette).
 *
 * miette writes control characters as they are, and URLs without escapes, which isn't always JSON. Here it is.
 */
#include <miette/json.hpp>

#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>

#include "../unicode/text.hpp"
#include "common.hpp"
#include "json.hpp"

namespace miette {
namespace json {

/** @brief Appends a JSON string. */
void append_string(std::string& out, std::string_view text) {
    constexpr std::string_view digits = "0123456789abcdef";
    out += '"';
    for (const char c : text) {
        switch (c) {
        case '\\':
            out += "\\\\";
            break;
        case '"':
            out += "\\\"";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\t':
            out += "\\t";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        default:
            if (const auto byte = static_cast<unsigned char>(c); byte < 0x20) {
                out += "\\u00";
                out += digits[byte / 16U];
                out += digits[byte % 16U];
            } else {
                out += c;
            }
        }
    }
    out += '"';
}

/** @brief Appends a key with a string, and a comma. */
void append_member(std::string& out, std::string_view key, std::string_view value) {
    append_string(out, key);
    out += ": ";
    append_string(out, value);
    out += ',';
}

/** @brief The same, or nothing when there is no value. */
void append_member(std::string& out, std::string_view key, const std::optional<std::string>& value) {
    if (value.has_value()) {
        append_member(out, key, std::string_view(*value));
    }
}

} // namespace json

namespace {

using json::append_member;
using json::append_string;
using rendering::Level;

/** @brief Appends the name of the diagnostic's source, read at its first label; empty when it has none. */
void append_filename(std::string& out, const SourceCode& source, const std::vector<LabeledSpan>& labels) {
    std::string name;
    const auto first = std::ranges::find_if(
        labels, [&](const LabeledSpan& label) { return rendering::other_source(label, &source) == nullptr; });
    if (first != labels.end()) {
        if (const auto read = source.read_span(first->inner(), 0, 0); read.is_ok()) {
            name = (*read)->name().value_or("");
        }
    }
    append_member(out, "filename", std::string_view(name));
}

/** @brief Appends the key `span`. */
void append_span(std::string& out, const SourceSpan& span) {
    out += "\"span\": {\"offset\": " + std::to_string(span.offset()) + ",\"length\": " + std::to_string(span.len()) + '}';
}

/** @brief Appends the key `fixes`, which miette doesn't have, after a comma; or nothing when there are none. */
void append_fixes(std::string& out, const std::vector<Fix>& fixes) {
    if (fixes.empty()) {
        return;
    }
    out += ",\"fixes\": [";
    std::string_view comma;
    for (const Fix& fix : fixes) {
        out += comma;
        out += '{';
        append_member(out, "message", std::string_view(fix.message()));
        out += fix.is_certain() ? "\"maybe_incorrect\": false,\"edits\": [" : "\"maybe_incorrect\": true,\"edits\": [";
        std::string_view edit_comma;
        for (const FixEdit& edit : fix.edits()) {
            out += edit_comma;
            out += '{';
            append_span(out, edit.span());
            out += ",\"replacement\": ";
            append_string(out, edit.replacement());
            out += '}';
            edit_comma = ",";
        }
        out += "]}";
        comma = ",";
    }
    out += ']';
}

/** @brief Appends a diagnostic whose labels are in `parent_source` when it has no source of its own. */
void append_diagnostic(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* parent_source) {
    out += '{';
    append_member(out, "message", std::string_view(d.message()));
    append_member(out, "code", d.code());
    append_member(out, "severity", rendering::severity_name(d.severity()));

    out += "\"causes\": [";
    std::string_view comma;
    for (const rendering::Cause& cause : rendering::causes_of(d)) {
        out += comma;
        append_string(out, cause.diagnostic.message());
        comma = ",";
    }
    out += "],";
    append_member(out, "url", d.url());
    append_member(out, "help", d.help());

    const SourceCode* own = d.source_code();
    const SourceCode* source = own != nullptr ? own : parent_source;
    const std::vector<LabeledSpan> labels = d.labels();
    if (source != nullptr) {
        append_filename(out, *source, labels);
    }
    out += "\"labels\": [";
    comma = "";
    for (const LabeledSpan& label : labels) {
        out += comma;
        out += '{';
        append_member(out, "label", label.label());
        append_span(out, label.inner());
        if (const SourceCode* other = rendering::other_source(label, source)) {
            out += ',';
            append_string(out, "filename");
            out += ": ";
            append_string(out, rendering::name_of(*other, label.inner()).value_or(""));
        }
        out += '}';
        comma = ",";
    }
    out += "],\"related\": [";
    comma = "";
    d.for_each_related([&](DiagnosticRef related) {
        if (level.admits(related)) {
            out += comma;
            append_diagnostic(out, Level(related, level), related, source);
            comma = ",";
        }
    });
    out += ']';
    append_fixes(out, d.fixes());
    out += '}';
}

} // namespace

void JsonReportHandler::render_report(std::string& out, DiagnosticRef diagnostic) const {
    std::string text;
    append_diagnostic(text, Level(diagnostic), diagnostic, nullptr);
    out += unicode::to_valid(text);
}

void JsonReportHandler::debug(DiagnosticRef diagnostic, std::string& out) const { render_report(out, diagnostic); }

} // namespace miette
