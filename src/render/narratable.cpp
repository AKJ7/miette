/**
 * @file narratable.cpp
 * @brief `NarratableReportHandler`: a port of Rust's miette 7.6.0, src/handlers/narratable.rs, under the Apache
 * License 2.0 (LICENSE-miette).
 *
 * Where miette gives up on the whole report, because a label isn't in the source or the source isn't UTF-8, this
 * says so and goes on.
 */
#include <miette/narratable.hpp>

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "../unicode/tables.hpp"
#include "../unicode/text.hpp"
#include "common.hpp"

namespace miette {
namespace {

using rendering::end_of;
using rendering::Level;
using rendering::Line;

/**
 * @brief The column of an offset in a line, from 1.
 *
 * @param text the line.
 * @param offset the offset in it.
 * @param start whether this is the first column of a label, or the last: the one before the offset.
 */
std::size_t column_of(std::string_view text, std::size_t offset, bool start) {
    std::size_t column = 0;
    std::size_t i = 0;
    while (i < text.size() && i < offset) {
        const unicode::Decoded d = unicode::decode(text, i);
        column += unicode::char_width(d.c);
        i += d.size;
    }
    if (i == offset) { // it isn't inside a character, or after the text
        column = unicode::string_width(text.substr(0, offset));
    }
    return column + (start ? 1 : 0);
}

/** @brief Appends where a label is on a line, or nothing when it isn't. */
void describe_label(std::string& out, const Line& line, const LabeledSpan& label) {
    const std::size_t span_end = end_of(label.inner());
    const std::size_t line_end = line.offset + line.text.size();
    const bool starts_after = label.offset() >= line.offset;
    const bool ends_before = line.at_end_of_file || span_end <= line_end;
    const auto at_line = [&] { return " line " + std::to_string(line.number) + ", column"; };
    const auto start = [&] { return column_of(line.text, label.offset() - line.offset, true); };
    const auto end = [&] { return column_of(line.text, span_end - line.offset, false); };

    if (starts_after && ends_before) {
        const std::size_t first = start();
        const std::size_t last = label.is_empty() ? first : end();
        out += "    label at" + at_line();
        if (first == last) {
            out += ' ' + std::to_string(first);
        } else {
            out += "s " + std::to_string(first) + " to " + std::to_string(last);
        }
    } else if (starts_after && label.offset() <= line_end) {
        out += "    label starting at" + at_line() + ' ' + std::to_string(start());
    } else if (ends_before && span_end >= line.offset) {
        out += "    label ending at" + at_line() + ' ' + std::to_string(end());
    } else {
        return;
    }
    if (label.label().has_value()) {
        out += ": " + *label.label();
    }
    out += '\n';
}

/** @brief Describes the lines of a span and the labels on them. */
void render_context(std::string& out, const SpanContents& contents, const std::vector<LabeledSpan>& labels) {
    out += "Begin snippet";
    if (const std::optional<std::string_view> name = contents.name()) {
        out += " for ";
        out += *name;
    }
    out += " starting at line " + std::to_string(contents.line() + 1) + ", column " +
           std::to_string(contents.column() + 1) + "\n\n";
    rendering::LabelsByLine by_line(labels);
    for (const Line& line : rendering::split_lines(contents)) {
        out += "snippet line " + std::to_string(line.number) + ": ";
        out += line.text;
        out += '\n';
        for (const LabeledSpan* label : by_line.on(line)) {
            describe_label(out, line, *label);
        }
    }
}

/** @brief Describes the parts of one source around its labels; labels that are near share one. */
void render_source(std::string& out, const SourceCode& source, const std::vector<LabeledSpan>& labels, std::size_t around) {
    struct Context {
        SourceSpan span;
        std::size_t last_line; ///< Of the first label in it, as in miette.
    };
    std::vector<Context> contexts;
    for (const LabeledSpan& label : labels) {
        const auto read = source.read_span(label.inner(), around, around);
        if (read.is_err()) {
            out += "Failed to read contents for label `" + label.label().value_or("<none>") +
                   "` (offset: " + std::to_string(label.offset()) + ", length: " + std::to_string(label.len()) +
                   "): " + read.error().message() + '\n';
            return;
        }
        const SpanContents& contents = **read;
        if (!contexts.empty() && contexts.back().last_line >= contents.line()) {
            SourceSpan& left = contexts.back().span;
            const SourceSpan both = SourceSpan::range(left.offset(), std::max(end_of(left), end_of(label.inner())));
            if (source.read_span(both, around, around).is_ok()) {
                left = both;
                continue;
            }
        }
        contexts.push_back({label.inner(), contents.line() + contents.line_count()});
    }
    for (const Context& context : contexts) {
        if (const auto read = source.read_span(context.span, around, around); read.is_ok()) {
            render_context(out, **read, labels);
        }
    }
}

/** @brief Describes the source code around the labels, one source after the other. */
void render_snippets(std::string& out, DiagnosticRef d, const SourceCode* source, std::size_t around) {
    for (const rendering::SourceLabels& group : rendering::labels_by_source(d, source)) {
        render_source(out, *group.source, group.labels, around);
    }
}

/** @brief The message and the severity. */
void render_header(std::string& out, DiagnosticRef d) {
    out += d.message() + "\n    Diagnostic severity: ";
    out += rendering::severity_name(d.severity());
    out += '\n';
}

/** @brief The messages of the causes. */
void render_causes(std::string& out, DiagnosticRef d) {
    for (const rendering::Cause& cause : rendering::causes_of(d)) {
        out += "    Caused by: " + cause.diagnostic.message() + '\n';
    }
}

/** @brief The help, the fixes with the lines they change, the code and the URL. */
void render_footer(std::string& out, DiagnosticRef d, const SourceCode* source) {
    if (const std::optional<std::string> help = d.help()) {
        out += "diagnostic help: " + *help + '\n';
    }
    for (const Fix& fix : d.fixes()) {
        out += (fix.is_certain() ? "suggested fix: " : "possible fix: ") + fix.message() + '\n';
        for (const rendering::ChangedLine& line :
             source != nullptr ? rendering::changed_lines(fix, *source) : std::vector<rendering::ChangedLine>()) {
            out += (line.added ? "    add line " : "    remove line ") + std::to_string(line.number) + ": " + line.text + '\n';
        }
    }
    if (const std::optional<std::string> code = d.code()) {
        out += "diagnostic code: " + *code + '\n';
    }
    if (const std::optional<std::string> url = d.url()) {
        out += "For more details, see:\n" + *url + '\n';
    }
}

/** @brief The related diagnostics, whose labels are in `source` when they have no source of their own. */
void render_related(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* source,
                    std::size_t around) {
    bool first = true;
    d.for_each_related([&](DiagnosticRef related) {
        if (!level.admits(related)) {
            return;
        }
        if (std::exchange(first, false)) {
            out += '\n';
        }
        const SourceCode* own = related.source_code();
        const SourceCode* inner_source = own != nullptr ? own : source;
        out += rendering::severity_heading(related.severity());
        render_header(out, related);
        out += '\n';
        render_causes(out, related);
        render_snippets(out, related, inner_source, around);
        render_footer(out, related, inner_source);
        render_related(out, Level(related, level), related, inner_source, around);
    });
}

} // namespace

// --- options ------------------------------------------------------------------------------------

NarratableReportHandler NarratableReportHandler::with_cause_chain() && {
    cause_chain_ = true;
    return std::move(*this);
}

NarratableReportHandler NarratableReportHandler::without_cause_chain() && {
    cause_chain_ = false;
    return std::move(*this);
}

NarratableReportHandler NarratableReportHandler::with_footer(std::string footer) && {
    footer_ = std::move(footer);
    return std::move(*this);
}

NarratableReportHandler NarratableReportHandler::with_context_lines(std::size_t lines) && {
    context_lines_ = lines;
    return std::move(*this);
}

// --- rendering ----------------------------------------------------------------------------------

void NarratableReportHandler::render_report(std::string& out, DiagnosticRef diagnostic) const {
    std::string text;
    render_header(text, diagnostic);
    if (cause_chain_) {
        render_causes(text, diagnostic);
    }
    const SourceCode* source = diagnostic.source_code();
    render_snippets(text, diagnostic, source, context_lines_);
    render_footer(text, diagnostic, source);
    render_related(text, Level(diagnostic), diagnostic, source, context_lines_);
    if (footer_.has_value()) {
        text += *footer_ + '\n';
    }
    out += unicode::to_valid(text);
}

void NarratableReportHandler::debug(DiagnosticRef diagnostic, std::string& out) const {
    render_report(out, diagnostic);
}

} // namespace miette
