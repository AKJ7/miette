/**
 * @file common.cpp
 * @brief What the report handlers share. `split_lines` and `causes_of` are ported from Rust's miette 7.6.0
 * (src/handlers/graphical.rs and src/diagnostic_chain.rs), under the Apache License 2.0 (LICENSE-miette).
 */
#include "common.hpp"

#include <algorithm>
#include <array>
#include <charconv>

#include "../unicode/tables.hpp"
#include "../unicode/text.hpp"

namespace miette::render {
namespace {

/** @brief How many diagnostics can be inside each other. */
constexpr std::size_t max_depth = 16;

/** @brief Whether Rust's `{:?}` writes a character as `\u{...}`: controls, and what joins or changes others. */
bool is_escaped(char32_t c) noexcept {
    if (c >= 0x1F3FB && c <= 0x1F3FF) {
        return false; // skin tones, which are characters of their own too
    }
    switch (unicode::grapheme_class(c)) {
    case unicode::GraphemeClass::Control:
    case unicode::GraphemeClass::CR:
    case unicode::GraphemeClass::LF:
    case unicode::GraphemeClass::Extend:
    case unicode::GraphemeClass::ExtendLinker:
    case unicode::GraphemeClass::ExtendIndic:
    case unicode::GraphemeClass::ZWJ:
        return true;
    default:
        return false;
    }
}

/** @brief The cause after `cause`. */
std::optional<Cause> next_cause(const Cause& cause) {
    if (cause.in_full) {
        if (const std::optional<DiagnosticRef> next = cause.diagnostic.diagnostic_source()) {
            return Cause{*next, true};
        }
    }
    if (const std::optional<DiagnosticRef> next = cause.diagnostic.source()) {
        return Cause{*next, false};
    }
    return std::nullopt;
}

} // namespace

// --- diagnostics --------------------------------------------------------------------------------

std::vector<Cause> causes_of(DiagnosticRef diagnostic) {
    std::vector<Cause> causes;
    // Brent's algorithm: the chain is compared with a diagnostic that moves ahead in ever longer steps, which
    // finds a circle without comparing everything with everything.
    DiagnosticRef mark = diagnostic;
    std::size_t steps = 0;
    std::size_t limit = 1;
    for (std::optional<Cause> cause = next_cause({diagnostic, true}); cause.has_value(); cause = next_cause(*cause)) {
        if (cause->diagnostic.same_as(mark)) {
            // `steps + 1` is the length of the circle; keep every diagnostic in it once.
            const std::size_t length = steps + 1;
            const auto at = [&](std::size_t i) { return i == 0 ? diagnostic : causes[i - 1].diagnostic; };
            std::size_t start = 0;
            while (start + length <= causes.size() && !at(start).same_as(at(start + length))) {
                ++start;
            }
            causes.resize(std::min(causes.size(), start + length - 1), *cause);
            return causes;
        }
        causes.push_back(*cause);
        if (++steps == limit) {
            mark = cause->diagnostic;
            steps = 0;
            limit *= 2;
        }
    }
    return causes;
}

bool Level::admits(DiagnosticRef diagnostic) const noexcept {
    if (depth_ + 1 >= max_depth) {
        return false;
    }
    for (const Level* level = this; level != nullptr; level = level->parent_) {
        if (level->diagnostic_.same_as(diagnostic)) {
            return false;
        }
    }
    return true;
}

std::string_view severity_name(Severity severity) noexcept {
    switch (severity) {
    case Severity::Advice:
        return "advice";
    case Severity::Warning:
        return "warning";
    case Severity::Error:
        break;
    }
    return "error";
}

std::string_view severity_heading(Severity severity) noexcept {
    switch (severity) {
    case Severity::Advice:
        return "Advice: ";
    case Severity::Warning:
        return "Warning: ";
    case Severity::Error:
        break;
    }
    return "Error: ";
}

std::string debug_text(const MietteError& error) {
    if (error.kind() == MietteErrorKind::OutOfBounds) {
        return "OutOfBounds";
    }
    std::string text = "IoError(";
    append_quoted(text, error.message());
    text += ')';
    return text;
}

void append_quoted(std::string& out, std::string_view text) {
    out += '"';
    for (std::size_t i = 0; i < text.size();) {
        const unicode::Decoded d = unicode::decode(text, i);
        switch (d.c) {
        case U'"':
            out += "\\\"";
            break;
        case U'\\':
            out += "\\\\";
            break;
        case U'\n':
            out += "\\n";
            break;
        case U'\r':
            out += "\\r";
            break;
        case U'\t':
            out += "\\t";
            break;
        case U'\0':
            out += "\\0";
            break;
        default:
            if (is_escaped(d.c)) {
                std::array<char, 8> digits{};
                const auto end = std::to_chars(digits.data(), digits.data() + digits.size(),
                                               static_cast<unsigned>(d.c), 16).ptr;
                out += "\\u{";
                out.append(digits.data(), end);
                out += '}';
            } else {
                out += text.substr(i, d.size);
            }
        }
        i += d.size;
    }
    out += '"';
}

// --- source code --------------------------------------------------------------------------------

std::vector<Line> split_lines(const SpanContents& contents) {
    const std::string_view data = contents.data();
    const std::size_t offset = contents.span().offset();
    std::vector<Line> lines;
    std::size_t number = contents.line();
    for (std::size_t start = 0; start < data.size();) {
        const std::size_t newline = data.find('\n', start);
        std::size_t text_end = std::min(newline, data.size());
        const std::size_t end = std::min(text_end + 1, data.size());
        bool at_end_of_file = end == data.size() && newline != std::string_view::npos;
        if (newline == std::string_view::npos && data.ends_with('\r')) {
            // A lone `\r` at the end belongs to the text, but miette takes it for a line end when it counts.
            at_end_of_file = true;
        } else {
            ++number;
            if (newline != std::string_view::npos && newline > start && data[newline - 1] == '\r') {
                --text_end;
            }
        }
        lines.push_back({number, offset + start, end - start, data.substr(start, text_end - start), at_end_of_file});
        start = end;
    }
    return lines;
}

std::vector<LabeledSpan> sorted_labels(DiagnosticRef diagnostic) {
    std::vector<LabeledSpan> labels = diagnostic.labels();
    std::ranges::stable_sort(labels, {}, &LabeledSpan::offset);
    return labels;
}

} // namespace miette::render
