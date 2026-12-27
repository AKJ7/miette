/**
 * @file common.hpp
 * @brief What the report handlers share: walking causes and related diagnostics, and reading the lines of
 * labels. Not API.
 */
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/diagnostic.hpp>

namespace miette::rendering {

// --- numbers ------------------------------------------------------------------------------------

/** @brief `a - b`, or 0. */
[[nodiscard]] constexpr std::size_t saturating_sub(std::size_t a, std::size_t b) noexcept { return a > b ? a - b : 0; }

/** @brief The offset after a span, or the largest offset when that overflows. */
[[nodiscard]] constexpr std::size_t end_of(const SourceSpan& span) noexcept {
    const std::size_t end = span.offset() + span.len();
    return end >= span.offset() ? end : static_cast<std::size_t>(-1);
}

// --- diagnostics --------------------------------------------------------------------------------

/** @brief A cause, and whether it is one to show in full. */
struct Cause {
    DiagnosticRef diagnostic;
    bool in_full;
};

/**
 * @brief The causes of a diagnostic, outermost first: miette's `DiagnosticChain`.
 *
 * It follows `diagnostic_source()`, and from the first diagnostic without one, `source()`. It ends before a
 * diagnostic that it already has.
 */
[[nodiscard]] std::vector<Cause> causes_of(DiagnosticRef diagnostic);

/**
 * @brief A diagnostic that is being rendered, inside the ones it is a cause of or related to.
 *
 * Diagnostics can refer to each other in a circle, so there is a limit to how deep they are followed.
 */
class Level {
public:
    /** @brief The outermost diagnostic. */
    explicit Level(DiagnosticRef diagnostic) noexcept : diagnostic_(diagnostic) {}
    /** @brief A diagnostic inside another. */
    Level(DiagnosticRef diagnostic, const Level& parent) noexcept
        : diagnostic_(diagnostic), parent_(&parent), depth_(parent.depth_ + 1) {}

    /** @brief Whether to render a diagnostic inside this one: it isn't one of those around it, or too deep. */
    [[nodiscard]] bool admits(DiagnosticRef diagnostic) const noexcept;

private:
    DiagnosticRef diagnostic_;
    const Level* parent_ = nullptr;
    std::size_t depth_ = 0;
};

/** @brief `error`, `warning` or `advice`. */
[[nodiscard]] std::string_view severity_name(Severity severity) noexcept;
/** @brief `Error: `, `Warning: ` or `Advice: `, which come before a related diagnostic. */
[[nodiscard]] std::string_view severity_heading(Severity severity) noexcept;

/** @brief What Rust's `{:?}` writes for a `MietteError`. */
[[nodiscard]] std::string debug_text(const MietteError& error);

/** @brief Appends a text in quotes, with escapes, as Rust's `{:?}` does. */
void append_quoted(std::string& out, std::string_view text);

// --- source code --------------------------------------------------------------------------------

/** @brief A line of source code. */
struct Line {
    std::size_t number;      ///< From 1.
    std::size_t offset;      ///< Where it is in the source.
    std::size_t length;      ///< Its bytes, with the line end.
    std::string_view text;   ///< It, without the line end.
    bool at_end_of_file;     ///< Whether the contents end with its line end.
};

/** @brief The lines of what `read_span` returned, which they refer to. Only `\n` and `\r\n` end a line. */
[[nodiscard]] std::vector<Line> split_lines(const SpanContents& contents);

/** @brief The labels of a diagnostic that are in the same source. */
struct SourceLabels {
    const SourceCode* source;        ///< Never null. It lives as long as the diagnostic and `labels`.
    std::vector<LabeledSpan> labels; ///< By offset.
};

/**
 * @brief The labels of a diagnostic, by source: first the one of the primary label, or else of the first; then the others in the
 * order of their first labels. Labels without any source are left out.
 *
 * @param diagnostic the diagnostic.
 * @param source the source of the labels that don't have their own, or null.
 */
[[nodiscard]] std::vector<SourceLabels> labels_by_source(DiagnosticRef diagnostic, const SourceCode* source);

/** @brief The source of a label when it isn't `source`, that of the diagnostic; or null. */
[[nodiscard]] const SourceCode* other_source(const LabeledSpan& label, const SourceCode* source) noexcept;

/** @brief The name of a source, if it has one and can be read at `span` or its beginning. */
[[nodiscard]] std::optional<std::string> name_of(const SourceCode& source, const SourceSpan& span);

/** @brief The span of a label. */
[[nodiscard]] inline const SourceSpan& span_of(const LabeledSpan& label) noexcept { return label.inner(); }

/**
 * @brief Finds the labels that can have something to do with a line, for lines from top to bottom, without looking at
 * every label for every line.
 *
 * @tparam Label a type with a `span_of`.
 */
template <class Label>
class LabelsByLine {
public:
    /** @param labels the labels, by offset. */
    explicit LabelsByLine(const std::vector<Label>& labels) noexcept : labels_(labels) {}

    /** @brief The labels that touch the line or its ends, in their order, and at the end of the file all after it. */
    const std::vector<const Label*>& on(const Line& line) {
        std::erase_if(open_, [&](const Label* label) { return end_of(span_of(*label)) < line.offset; });
        for (; next_ < labels_.size(); ++next_) {
            const SourceSpan& span = span_of(labels_[next_]);
            if (span.offset() > line.offset + line.length && !line.at_end_of_file) {
                break;
            }
            if (end_of(span) >= line.offset) {
                open_.push_back(&labels_[next_]);
            }
        }
        return open_;
    }

private:
    const std::vector<Label>& labels_;
    std::size_t next_ = 0;            ///< The first label that is after the lines so far.
    std::vector<const Label*> open_; ///< The labels before it that aren't over yet.
};

// --- fixes --------------------------------------------------------------------------------------

/** @brief A line that a fix removes or adds. */
struct ChangedLine {
    bool added;         ///< Whether it is new.
    std::size_t number; ///< From 1, in the old or in the new text.
    std::string text;   ///< It, without the line end.
};

/**
 * @brief The lines that are different after a fix, as in a diff: for each place, the old ones before the new ones.
 *
 * @return the lines, or none when the source can't be read there or the edits overlap.
 */
[[nodiscard]] std::vector<ChangedLine> changed_lines(const Fix& fix, const SourceCode& source);

} // namespace miette::rendering
