/**
 * @file json.cpp
 * @brief `JsonReportHandler`: a port of Rust's miette 7.6.0, src/handlers/json.rs, under the Apache License 2.0
 * (LICENSE-miette).
 *
 * miette writes control characters as they are, and URLs without escapes, which isn't always JSON. Here it is.
 */
#include <miette/json.hpp>

#include <optional>
#include <string_view>
#include <vector>

#include "../unicode/text.hpp"
#include "common.hpp"

namespace miette {
namespace {

using render::Level;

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

/** @brief Appends the name of the source of the first label; empty when it has none. */
void append_filename(std::string& out, const SourceCode& source, const std::vector<LabeledSpan>& labels) {
    std::string name;
    if (!labels.empty()) {
        if (const auto read = source.read_span(labels.front().inner(), 0, 0); read.is_ok()) {
            name = (*read)->name().value_or("");
        }
    }
    append_member(out, "filename", std::string_view(name));
}

/** @brief Appends a diagnostic whose labels are in `parent_source` when it has no source of its own. */
void append_diagnostic(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* parent_source) {
    out += '{';
    append_member(out, "message", std::string_view(d.message()));
    append_member(out, "code", d.code());
    append_member(out, "severity", render::severity_name(d.severity()));

    out += "\"causes\": [";
    std::string_view comma;
    for (const render::Cause& cause : render::causes_of(d)) {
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
        out += "\"span\": {\"offset\": " + std::to_string(label.offset()) +
               ",\"length\": " + std::to_string(label.len()) + "}}";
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
    out += "]}";
}

} // namespace

void JsonReportHandler::render_report(std::string& out, DiagnosticRef diagnostic) const {
    std::string text;
    append_diagnostic(text, Level(diagnostic), diagnostic, nullptr);
    out += unicode::to_valid(text);
}

void JsonReportHandler::debug(DiagnosticRef diagnostic, std::string& out) const { render_report(out, diagnostic); }

} // namespace miette
