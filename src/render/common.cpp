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

namespace miette::rendering {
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

const SourceCode* other_source(const LabeledSpan& label, const SourceCode* source) noexcept {
    const SourceCode* own = label.source_code();
    return own != nullptr && (source == nullptr || own->identity() != source->identity()) ? own : nullptr;
}

std::vector<SourceLabels> labels_by_source(DiagnosticRef diagnostic, const SourceCode* source) {
    std::vector<SourceLabels> groups;
    std::size_t first = 0;
    bool has_primary = false;
    for (LabeledSpan& label : diagnostic.labels()) {
        const SourceCode* other = other_source(label, source);
        const SourceCode* in = other != nullptr ? other : source;
        if (in == nullptr) {
            continue;
        }
        // Most diagnostics have one source, and the others few, so this is no search.
        auto group = std::ranges::find_if(groups, [&](const SourceLabels& g) {
            return g.source == in || (other != nullptr && g.source->identity() == other->identity());
        });
        if (group == groups.end()) {
            group = groups.insert(group, {in, {}});
        }
        if (label.primary() && !has_primary) {
            has_primary = true;
            first = static_cast<std::size_t>(group - groups.begin());
        }
        group->labels.push_back(std::move(label));
    }
    for (SourceLabels& group : groups) {
        std::ranges::stable_sort(group.labels, {}, &LabeledSpan::offset);
    }
    const auto primary = groups.begin() + static_cast<std::ptrdiff_t>(first);
    if (primary != groups.begin()) {
        std::rotate(groups.begin(), primary, primary + 1);
    }
    return groups;
}

std::optional<std::string> name_of(const SourceCode& source, const SourceSpan& span) {
    auto read = source.read_span(span, 0, 0);
    if (read.is_err()) {
        read = source.read_span(SourceSpan(0, 0), 0, 0);
    }
    return read.is_ok() ? std::optional<std::string>((*read)->name()) : std::nullopt;
}

// --- fixes --------------------------------------------------------------------------------------

namespace {

/** @brief The lines of a text, without their line ends. */
std::vector<std::string_view> lines_of(std::string_view text) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        const std::size_t newline = text.find('\n');
        std::string_view line = text.substr(0, newline);
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        lines.push_back(line);
    }
    return lines;
}

/** @brief Whole lines of a source, and the edits in them. */
struct Hunk {
    std::unique_ptr<SpanContents> contents; ///< What `old` refers to.
    std::string_view old;
    std::size_t offset; ///< Of `old` in the source.
    std::size_t number; ///< Of its first line, from 1.
    std::vector<const FixEdit*> edits;

    [[nodiscard]] std::size_t end() const noexcept { return offset + old.size(); }
};

/** @brief The whole lines a span touches, or nothing when it isn't in the source. */
std::optional<Hunk> read_hunk(const SourceCode& source, const SourceSpan& span) {
    auto read = source.read_span(span, 1, 1); // without context, it wouldn't be whole lines
    if (read.is_err()) {
        return std::nullopt;
    }
    Hunk hunk{*std::move(read), {}, span.offset(), 0, {}};
    const std::string_view data = hunk.contents->data();
    const std::size_t begin = hunk.contents->span().offset();
    if (span.offset() < begin || end_of(span) > begin + data.size()) {
        return std::nullopt;
    }
    const std::size_t first = span.offset() - begin;
    const std::size_t last = end_of(span) - begin;
    const std::size_t before = first == 0 ? std::string_view::npos : data.rfind('\n', first - 1);
    const std::size_t start = before == std::string_view::npos ? 0 : before + 1;
    // A span that ends with a line end doesn't touch the next line.
    const std::size_t newline = last > first && data[last - 1] == '\n' ? last - 1 : data.find('\n', last);
    const std::size_t stop = newline == std::string_view::npos ? data.size() : newline + 1;
    hunk.old = data.substr(start, stop - start);
    hunk.offset = begin + start;
    hunk.number = hunk.contents->line() + 1 +
                  static_cast<std::size_t>(std::ranges::count(data.substr(0, start), '\n'));
    return hunk;
}

/** @brief Makes a hunk go on until an offset, which is the end of a line. */
bool extend(Hunk& hunk, const SourceCode& source, std::size_t end) {
    std::optional<Hunk> longer = read_hunk(source, SourceSpan::range(hunk.offset, end));
    if (!longer.has_value()) {
        return false;
    }
    longer->edits = std::move(hunk.edits);
    hunk = *std::move(longer);
    return true;
}

} // namespace

std::vector<ChangedLine> changed_lines(const Fix& fix, const SourceCode& source) {
    std::vector<const FixEdit*> edits;
    for (const FixEdit& edit : fix.edits()) {
        edits.push_back(&edit);
    }
    // An insertion comes before what is replaced at the same offset, as when the fix is applied.
    std::ranges::stable_sort(edits, {}, [](const FixEdit* edit) {
        return std::pair(edit->span().offset(), end_of(edit->span()));
    });
    std::vector<Hunk> hunks;
    std::size_t done = 0;
    for (const FixEdit* edit : edits) {
        if (edit->span().offset() < done) {
            return {};
        }
        done = end_of(edit->span());
        std::optional<Hunk> hunk = read_hunk(source, edit->span());
        if (!hunk.has_value()) {
            return {};
        }
        if (!hunks.empty() && hunk->offset < hunks.back().end()) { // they share a line
            Hunk& last = hunks.back();
            if (hunk->end() > last.end() && !extend(last, source, hunk->end())) {
                return {};
            }
            last.edits.push_back(edit);
        } else {
            hunk->edits.push_back(edit);
            hunks.push_back(*std::move(hunk));
        }
        // Without its line end, the last line becomes one with the next line.
        Hunk& last = hunks.back();
        if (!edit->span().is_empty() && done == last.end() && last.old.ends_with('\n') &&
            !edit->replacement().ends_with('\n')) {
            const std::optional<Hunk> next = read_hunk(source, SourceSpan(done, 0));
            if (next.has_value() && next->end() > done && !extend(last, source, next->end())) {
                return {};
            }
        }
    }

    std::vector<ChangedLine> changed;
    std::size_t lines_added = 0;
    std::size_t lines_removed = 0;
    for (const Hunk& hunk : hunks) {
        std::string text;
        std::size_t at = hunk.offset;
        for (const FixEdit* edit : hunk.edits) {
            text += hunk.old.substr(at - hunk.offset, edit->span().offset() - at);
            text += edit->replacement();
            at = end_of(edit->span());
        }
        text += hunk.old.substr(at - hunk.offset);

        const std::vector<std::string_view> before = lines_of(hunk.old);
        const std::vector<std::string_view> after = lines_of(text);
        const std::size_t shorter = std::min(before.size(), after.size());
        std::size_t same = 0; // at the beginning
        while (same < shorter && before[same] == after[same]) {
            ++same;
        }
        std::size_t same_end = 0;
        while (same_end < shorter - same && before[before.size() - same_end - 1] == after[after.size() - same_end - 1]) {
            ++same_end;
        }
        for (std::size_t i = same; i < before.size() - same_end; ++i) {
            changed.push_back({false, hunk.number + i, std::string(before[i])});
        }
        for (std::size_t i = same; i < after.size() - same_end; ++i) {
            changed.push_back({true, hunk.number + i + lines_added - lines_removed, std::string(after[i])});
        }
        lines_added += after.size();
        lines_removed += before.size();
    }
    return changed;
}

} // namespace miette::rendering
