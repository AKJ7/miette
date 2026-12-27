/**
 * @file graphical.cpp
 * @brief `GraphicalReportHandler`: a port of Rust's miette 7.6.0, src/handlers/graphical.rs, function by
 * function, under the Apache License 2.0 (LICENSE-miette).
 *
 * Labels in several sources and fixes are additions, which change nothing for a diagnostic without them.
 *
 * It differs only where miette panics, gives up or loses its place: source code that isn't UTF-8, a source that
 * reads a span once but not twice, and diagnostics that refer to each other in a circle.
 */
#include <miette/graphical.hpp>

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "../unicode/tables.hpp"
#include "../unicode/text.hpp"
#include "../wrap/wrap.hpp"
#include "common.hpp"

namespace miette {
namespace detail {
namespace {

using rendering::Cause;
using rendering::end_of;
using rendering::Level;
using rendering::Line;
using rendering::saturating_sub;

/** @brief `text`, `count` times. */
std::string repeat(std::string_view text, std::size_t count) {
    std::string result;
    result.reserve(text.size() * count);
    for (; count > 0; --count) {
        result += text;
    }
    return result;
}

/** @brief The number of characters, those of escape codes included. */
std::size_t count_characters(std::string_view text) noexcept {
    return static_cast<std::size_t>(
        std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; }));
}

/** @brief The escape codes between two styles: those of owo-colors' `StyledList`. */
std::string transition(const Style& from, const Style& to) {
    if (from == to) {
        return {};
    }
    Style added = to;
    bool removes = (from.foreground.has_value() && !to.foreground.has_value()) ||
                   (from.background.has_value() && !to.background.has_value());
    if (from.foreground == to.foreground) {
        added.foreground.reset();
    }
    if (from.background == to.background) {
        added.background.reset();
    }
    for (bool Style::*const flag : {&Style::bold, &Style::dimmed, &Style::italic, &Style::underline, &Style::blink,
                                    &Style::blink_fast, &Style::reversed, &Style::hidden, &Style::strikethrough}) {
        removes = removes || (from.*flag && !(to.*flag));
        added.*flag = to.*flag && !(from.*flag);
    }
    return removes ? "\x1b[0m" + to.prefix() : added.prefix();
}

/** @brief A label, with its color. It refers to the `LabeledSpan`. */
struct FancySpan {
    const std::optional<std::string>* text;        ///< The text.
    std::optional<std::vector<std::string>> label; ///< The lines of the text, painted.
    SourceSpan span;
    Style style;

    FancySpan(const LabeledSpan& labeled, Style painted) : text(&labeled.label()), span(labeled.inner()), style(painted) {
        if (labeled.label().has_value()) {
            label.emplace();
            for (std::string_view rest = *labeled.label();;) {
                const std::size_t end = rest.find('\n');
                label->push_back(style.apply(rest.substr(0, end)));
                if (end == std::string_view::npos) {
                    break;
                }
                rest.remove_prefix(end + 1);
            }
        }
    }

    [[nodiscard]] std::size_t offset() const noexcept { return span.offset(); }
    [[nodiscard]] std::size_t len() const noexcept { return span.len(); }
    [[nodiscard]] std::size_t end() const noexcept { return end_of(span); }
};

/** @brief The span of a label. */
const SourceSpan& span_of(const FancySpan& label) noexcept { return label.span; }

/** @brief Which line of a label's text is being drawn. */
enum class LabelLine {
    Only,  ///< The text has one line, or this isn't the text.
    First, ///< The first of several.
    Rest,  ///< One of the others.
};

// --- where a label is on a line -----------------------------------------------------------------

/** @brief Whether the span starts and ends on the line. */
bool is_within(const Line& line, const FancySpan& span) noexcept {
    return span.offset() >= line.offset && span.end() <= line.offset + line.length;
}

/** @brief Whether the span starts on the line, as far as `applies` is concerned. */
bool has_start(const Line& line, const FancySpan& span) noexcept {
    return span.offset() >= line.offset && span.offset() < line.offset + line.length;
}

/** @brief Whether the last byte of the span is on the line; an empty span counts as one byte. */
bool has_end(const Line& line, const FancySpan& span) noexcept {
    const std::size_t end = span.len() == 0 ? end_of({span.offset(), 1}) : span.end();
    return end > line.offset && end <= line.offset + line.length;
}

/** @brief Whether the span covers part of the line, or all of it. */
bool applies(const Line& line, const FancySpan& span) noexcept {
    const std::size_t end = span.len() == 0 ? end_of({span.offset(), 1}) : span.end();
    const bool passes = span.offset() < line.offset && end > line.offset + line.length;
    return has_start(line, span) || passes || has_end(line, span);
}

/** @brief Whether the span is drawn in the gutter of the line: it applies, but not only to this line. */
bool applies_to_gutter(const Line& line, const FancySpan& span) noexcept {
    return applies(line, span) && !(has_start(line, span) && has_end(line, span));
}

/** @brief Whether the span started before the line and ends after it. */
bool passes_by(const Line& line, const FancySpan& span) noexcept {
    return span.offset() < line.offset && span.end() > line.offset + line.length;
}

/** @brief Whether the span, which applies to the line, starts on it. */
bool starts(const Line& line, const FancySpan& span) noexcept { return span.offset() >= line.offset; }

/** @brief Whether the span, which applies to the line, ends on it. */
bool ends(const Line& line, const FancySpan& span) noexcept {
    return span.end() >= line.offset && span.end() <= line.offset + line.length;
}

} // namespace

/** @brief Draws diagnostics with the options of a handler. The ones inside a diagnostic have a copy. */
class GraphicalRenderer {
public:
    explicit GraphicalRenderer(const GraphicalReportHandler& options) noexcept
        : options_(options), width_(options.width_), cause_chain_(options.cause_chain_),
          footer_(options.footer_.has_value()) {}

    /** @brief Draws a diagnostic whose labels are in `parent_source` when it has no source of its own. */
    void render_report(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* parent_source) const {
        const SourceCode* source = source_of(d, parent_source);
        render_header(out, d, false);
        render_causes(out, level, d, source);
        render_snippets(out, d, source);
        render_help(out, d);
        render_fixes(out, d, source);
        render_related(out, level, d, source);
        if (footer_) {
            out += '\n';
            out += wrap(*options_.footer_, "  ", "  ");
            out += '\n';
        }
    }

private:
    // --- the parts of a report ------------------------------------------------------------------

    static const SourceCode* source_of(DiagnosticRef d, const SourceCode* parent) {
        const SourceCode* own = d.source_code();
        return own != nullptr ? own : parent;
    }

    [[nodiscard]] const ThemeCharacters& characters() const noexcept { return options_.theme_.characters; }
    [[nodiscard]] const ThemeStyles& styles() const noexcept { return options_.theme_.styles; }

    [[nodiscard]] const Style& severity_style(Severity severity) const noexcept {
        switch (severity) {
        case Severity::Advice:
            return styles().advice;
        case Severity::Warning:
            return styles().warning;
        case Severity::Error:
            break;
        }
        return styles().error;
    }

    [[nodiscard]] const std::string& severity_icon(Severity severity) const noexcept {
        switch (severity) {
        case Severity::Advice:
            return characters().advice;
        case Severity::Warning:
            return characters().warning;
        case Severity::Error:
            break;
        }
        return characters().error;
    }

    /** @brief Wraps and indents a text, or only indents it. */
    [[nodiscard]] std::string wrap(std::string_view text, std::string_view initial_indent,
                                   std::string_view subsequent_indent) const {
        const wrap::Options options{
            .width = saturating_sub(width_, 2),
            .initial_indent = initial_indent,
            .subsequent_indent = subsequent_indent,
            .break_words = options_.break_words_,
            .word_separator = options_.separator_,
            .word_splitter = options_.splitter_,
        };
        return options_.wrap_lines_ ? wrap::fill(text, options) : wrap::indent(text, options);
    }

    /** @brief The code and the URL. */
    void render_header(std::string& out, DiagnosticRef d, bool is_nested) const {
        using LinkStyle = GraphicalReportHandler::LinkStyle;
        const Style& style = severity_style(d.severity());
        const std::optional<std::string> code = d.code();
        const std::optional<std::string> url =
            options_.links_ == LinkStyle::None ? std::optional<std::string>() : d.url();
        bool need_newline = is_nested;
        if (options_.links_ == LinkStyle::Link && url.has_value()) {
            out += "\x1b]8;;" + *url + "\x1b\\";
            out += style.apply(code.has_value() ? *code + ' ' : std::string());
            out += styles().link.apply(options_.link_text_);
            out += "\x1b]8;;\x1b\\\n";
            need_newline = true;
        } else if (code.has_value()) {
            out += style.apply(*code);
            if (url.has_value()) {
                out += " (" + styles().link.apply(*url) + ')';
            }
            out += '\n';
            need_newline = true;
        }
        if (need_newline) {
            out += '\n';
        }
    }

    /** @brief The indentation of something under a diagnostic: `├─▶ ` and `│   `, or `╰─▶ ` and spaces. */
    struct Branch {
        std::string initial_indent;
        std::string subsequent_indent;
        std::size_t width; ///< What the second one takes from the width.
    };

    [[nodiscard]] Branch branch(const Style& style, bool is_last) const {
        const ThemeCharacters& c = characters();
        const std::string rest = "  " + (is_last ? " " : c.vbar) + "   ";
        Branch branch{
            .initial_indent = style.apply("  " + (is_last ? c.lbot : c.lcross) + c.hbar + c.rarrow + ' '),
            .subsequent_indent = style.apply(rest),
            .width = 0,
        };
        // miette counts the characters of the escape codes too, so reports with colors are narrower.
        branch.width = unicode::string_width(branch.subsequent_indent);
        return branch;
    }

    /** @brief Draws a diagnostic that is indented by `branch`. */
    [[nodiscard]] std::string render_inner(const Level& level, DiagnosticRef d, const SourceCode* source,
                                           const Branch& branch) const {
        GraphicalRenderer inner = *this;
        inner.footer_ = false;
        inner.cause_chain_ = false; // the causes of a cause are in the same list
        inner.width_ = saturating_sub(width_, branch.width);
        std::string out;
        inner.render_report(out, Level(d, level), d, source);
        out.erase(0, out.find_first_not_of('\n')); // there is an empty line when there is no header
        return out;
    }

    /** @brief The message and the causes. */
    void render_causes(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* source) const {
        const Style& style = severity_style(d.severity());
        out += wrap(d.message(), "  " + style.apply(severity_icon(d.severity())) + ' ',
                    "  " + style.apply(characters().vbar) + ' ');
        out += '\n';
        if (!cause_chain_) {
            return;
        }
        const std::vector<Cause> causes = rendering::causes_of(d);
        for (const Cause& cause : causes) {
            const Branch indents = branch(style, &cause == &causes.back());
            const std::string text = cause.in_full && level.admits(cause.diagnostic)
                                         ? render_inner(level, cause.diagnostic, source, indents)
                                         : cause.diagnostic.message();
            out += wrap(text, indents.initial_indent, indents.subsequent_indent);
            out += '\n';
        }
    }

    /** @brief The help. */
    void render_help(std::string& out, DiagnosticRef d) const {
        if (const std::optional<std::string> help = d.help()) {
            out += wrap(*help, styles().help.apply("  help: "), "        ");
            out += '\n';
        }
    }

    /** @brief The fixes, each with the lines it changes. */
    void render_fixes(std::string& out, DiagnosticRef d, const SourceCode* source) const {
        for (const Fix& fix : d.fixes()) {
            const std::string_view title = fix.is_certain() ? "  fix: " : "  possible fix: ";
            out += wrap(fix.message(), styles().help.apply(title), std::string(title.size(), ' '));
            out += '\n';
            if (source == nullptr) {
                continue;
            }
            const std::vector<rendering::ChangedLine> lines = rendering::changed_lines(fix, *source);
            std::size_t number_width = 0;
            for (const rendering::ChangedLine& line : lines) {
                number_width = std::max(number_width, std::to_string(line.number).size());
            }
            for (const rendering::ChangedLine& line : lines) {
                const std::string number = std::to_string(line.number);
                out += "   " + styles().linum.apply(std::string(number_width - number.size(), ' ') + number) + ' ';
                out += line.added ? styles().help.apply("+") : styles().error.apply("-");
                out += line.text.empty() ? "" : " ";
                render_line_text(out, line.text, {});
            }
        }
    }

    /** @brief The related diagnostics. */
    void render_related(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* source) const {
        if (options_.related_as_nested_) {
            render_nested_related(out, level, d, source);
            return;
        }
        GraphicalRenderer inner = *this;
        inner.cause_chain_ = true;
        d.for_each_related([&](DiagnosticRef related) {
            if (!level.admits(related)) {
                return;
            }
            const Level inner_level(related, level);
            const SourceCode* inner_source = source_of(related, source);
            out += '\n';
            out += rendering::severity_heading(related.severity());
            inner.render_header(out, related, true);
            inner.render_causes(out, inner_level, related, inner_source);
            inner.render_snippets(out, related, inner_source);
            inner.render_help(out, related);
            inner.render_fixes(out, related, inner_source);
            inner.render_related(out, inner_level, related, inner_source);
        });
    }

    /** @brief The related diagnostics, drawn like causes. */
    void render_nested_related(std::string& out, const Level& level, DiagnosticRef d, const SourceCode* source) const {
        const Style& style = severity_style(d.severity());
        // The last one is drawn differently, and is only known to be the last after the loop.
        std::optional<std::string> previous;
        const auto write = [&](bool is_last) {
            if (previous.has_value()) {
                const Branch indents = branch(style, is_last);
                out += wrap(*previous, indents.initial_indent, indents.subsequent_indent);
                out += '\n';
            }
        };
        const Branch any = branch(style, false); // both have the same width
        d.for_each_related([&](DiagnosticRef related) {
            if (!level.admits(related)) {
                return;
            }
            std::string text = render_inner(level, related, source, any);
            text.erase(text.find_last_not_of('\n') + 1);
            write(false);
            previous = std::move(text);
        });
        write(true);
    }

    // --- source code ----------------------------------------------------------------------------

    /** @brief A part of a source to draw, with the labels in it. */
    struct Context {
        const SourceCode* source;
        const std::vector<LabeledSpan>* labels; ///< All that are in the source, by offset.
        std::size_t first_color;                ///< The number of labels in the sources before this one.
        SourceSpan span;
        std::unique_ptr<SpanContents> contents;
    };

    /** @brief The labels, each with the source code around it; labels that are near share it. */
    void render_snippets(std::string& out, DiagnosticRef d, const SourceCode* source) const {
        const std::vector<rendering::SourceLabels> groups = rendering::labels_by_source(d, source);
        std::vector<Context> contexts;
        std::size_t colors = 0;
        for (const rendering::SourceLabels& group : groups) {
            const std::size_t before = contexts.size();
            if (!find_contexts(out, contexts, group, colors)) {
                contexts.erase(contexts.begin() + static_cast<std::ptrdiff_t>(before), contexts.end()); // nothing of a source with an unreadable label, as in miette
            }
            colors += group.labels.size();
        }

        std::vector<FancySpan> painted;
        const SourceCode* painted_source = nullptr;
        const auto paint_labels_of = [&](const Context& context) {
            if (std::exchange(painted_source, context.source) != context.source) {
                painted = paint(*context.labels, context.first_color);
            }
        };
        if (groups.size() <= 1) {
            for (const Context& context : contexts) {
                paint_labels_of(context);
                const std::vector<Line> lines = rendering::split_lines(*context.contents);
                const std::size_t number_width = width_of_numbers(lines);
                render_context(out, context, lines, painted, number_width, characters().ltop);
                render_end(out, number_width);
            }
            return;
        }
        // Several sources share one frame.
        std::size_t number_width = 0;
        for (const Context& context : contexts) {
            number_width = std::max(number_width, width_of_numbers(rendering::split_lines(*context.contents)));
        }
        for (const Context& context : contexts) {
            paint_labels_of(context);
            render_context(out, context, rendering::split_lines(*context.contents), painted, number_width,
                           &context == &contexts.front() ? characters().ltop : characters().lcross);
        }
        if (!contexts.empty()) {
            render_end(out, number_width);
        }
    }

    /** @brief Appends the parts of a source to draw; or says which label can't be read, and returns false. */
    bool find_contexts(std::string& out, std::vector<Context>& contexts, const rendering::SourceLabels& group,
                       std::size_t first_color) const {
        const std::size_t around = options_.context_lines_;
        const std::size_t first = contexts.size();
        for (const LabeledSpan& label : group.labels) {
            auto read = group.source->read_span(label.inner(), around, around);
            if (read.is_err()) {
                render_unreadable(out, label, read.error());
                return false;
            }
            std::unique_ptr<SpanContents> contents = *std::move(read);
            if (contexts.size() > first) {
                Context& left = contexts.back();
                if (left.contents->line() + left.contents->line_count() >= contents->line()) {
                    const SourceSpan both = SourceSpan::range(
                        left.span.offset(), std::max(end_of(left.span), end_of(label.inner())));
                    if (auto read_both = group.source->read_span(both, around, around); read_both.is_ok()) {
                        left.span = both;
                        left.contents = *std::move(read_both);
                        continue;
                    }
                }
            }
            contexts.push_back({group.source, &group.labels, first_color, label.inner(), std::move(contents)});
        }
        return true;
    }

    /** @brief How wide the numbers of some lines are. */
    static std::size_t width_of_numbers(const std::vector<Line>& lines) {
        return std::to_string(lines.empty() ? 0 : lines.back().number).size();
    }

    /** @brief The line below the source code. */
    void render_end(std::string& out, std::size_t number_width) const {
        out += std::string(number_width + 2, ' ') + characters().lbot + repeat(characters().hbar, 4) + '\n';
    }

    /** @brief Says that a label isn't in the source. */
    void render_unreadable(std::string& out, const LabeledSpan& label, const MietteError& error) const {
        const Style& link = styles().link;
        out += "  [" + styles().error.apply("Failed to read contents for label");
        out += " `" + link.apply(label.label().value_or("<none>"));
        out += "` (offset: " + link.apply(std::to_string(label.offset()));
        out += ", length: " + link.apply(std::to_string(label.len()));
        out += "): " + styles().warning.apply(rendering::debug_text(error)) + "]\n";
    }

    /** @brief The labels, painted in turn, from the color with the number `first_color` on. */
    [[nodiscard]] std::vector<FancySpan> paint(const std::vector<LabeledSpan>& labels, std::size_t first_color) const {
        const std::vector<Style>& highlights = styles().highlights;
        std::vector<FancySpan> spans;
        spans.reserve(labels.size());
        for (const LabeledSpan& label : labels) {
            spans.emplace_back(label, highlights.empty() ? Style() : highlights[(first_color + spans.size()) % highlights.size()]);
        }
        return spans;
    }

    /** @brief The lines of one context, and the labels on them, below a line that begins with `corner`. */
    void render_context(std::string& out, const Context& context, const std::vector<Line>& lines,
                        const std::vector<FancySpan>& painted, std::size_t number_width,
                        const std::string& corner) const {
        // The most labels that are in the gutter at once decide how wide it is.
        std::size_t max_gutter = 0;
        for (rendering::LabelsByLine by_line(painted); const Line& line : lines) {
            const auto count = std::ranges::count_if(by_line.on(line), [&](const FancySpan* label) {
                return !is_within(line, *label) && applies_to_gutter(line, *label);
            });
            max_gutter = std::max(max_gutter, static_cast<std::size_t>(count));
        }

        render_context_header(out, context, lines.size(), number_width, corner);
        const std::unique_ptr<HighlighterState> highlighter =
            options_.highlighter_ ? options_.highlighter_->start_highlighter_state(*context.contents) : nullptr;
        for (rendering::LabelsByLine by_line(painted); const Line& line : lines) {
            const std::vector<const FancySpan*>& labels = by_line.on(line);
            const std::string number = std::to_string(line.number);
            out += ' ';
            out += styles().linum.apply(std::string(number_width - number.size(), ' ') + number);
            out += ' ' + characters().vbar + ' ';
            render_line_gutter(out, max_gutter, line, labels);
            render_line_text(out, line.text,
                             highlighter ? highlighter->highlight_line(line.text) : std::vector<StyledSpan>());

            std::vector<const FancySpan*> single_line;
            std::vector<const FancySpan*> multi_line;
            for (const FancySpan* label : labels) {
                if (applies(line, *label)) {
                    (is_within(line, *label) ? single_line : multi_line).push_back(label);
                }
            }
            const Position position{line, labels, max_gutter, number_width};
            if (!single_line.empty()) {
                render_no_number(out, number_width);
                render_label_gutter(out, position, LabelLine::Only);
                render_single_line_labels(out, position, single_line);
            }
            for (const FancySpan* label : multi_line) {
                if (label->label.has_value() && ends(line, *label) && !starts(line, *label)) {
                    render_multi_line_end(out, position, *label);
                }
            }
        }
    }

    /** @brief The line above the source code, with its name and where the primary label is. */
    void render_context_header(std::string& out, const Context& context, std::size_t line_count, std::size_t number_width,
                               const std::string& corner) const {
        out += std::string(number_width + 2, ' ') + corner + characters().hbar;

        const LabeledSpan* primary = nullptr;
        for (const LabeledSpan& label : *context.labels) {
            if (context.span.offset() <= label.offset() && end_of(label.inner()) <= end_of(context.span) &&
                (primary == nullptr || (label.primary() && !primary->primary()))) {
                primary = &label;
            }
        }
        std::unique_ptr<SpanContents> primary_contents;
        if (primary != nullptr) {
            if (auto read = context.source->read_span(primary->inner(), 0, 0); read.is_ok()) {
                primary_contents = *std::move(read);
            }
        }
        const SpanContents& at = primary_contents ? *primary_contents : *context.contents;
        const std::string position = std::to_string(at.line() + 1) + ':' + std::to_string(at.column() + 1);
        if (const std::optional<std::string_view> name = at.name()) {
            std::string text(*name);
            if (options_.primary_span_start_) {
                text += ':' + position;
            }
            out += '[' + styles().link.apply(text) + "]\n";
        } else if (options_.primary_span_start_ && line_count > 1) {
            out += '[' + position + "]\n";
        } else {
            out += repeat(characters().hbar, 3) + '\n';
        }
    }

    /** @brief What the functions below need to know about the line they are under. */
    struct Position {
        const Line& line;
        const std::vector<const FancySpan*>& labels; ///< Those near the line.
        std::size_t max_gutter;
        std::size_t number_width;
    };

    /** @brief The beginning of a line that isn't source code. */
    void render_no_number(std::string& out, std::size_t number_width) const {
        out += std::string(number_width + 2, ' ') + characters().vbar_break + ' ';
    }

    /** @brief The labels over several lines that start, end or pass by at a line of source code. */
    void render_line_gutter(std::string& out, std::size_t max_gutter, const Line& line,
                            const std::vector<const FancySpan*>& labels) const {
        if (max_gutter == 0) {
            return;
        }
        const ThemeCharacters& c = characters();
        std::string gutter;
        std::size_t index = 0;
        bool arrow = false;
        for (const FancySpan* near : labels) {
            const FancySpan& label = *near;
            if (!applies_to_gutter(line, label)) {
                continue;
            }
            const bool starts_here = starts(line, label);
            if (starts_here || ends(line, label)) {
                gutter += label.style.apply(starts_here ? c.ltop : label.label.has_value() ? c.lcross : c.lbot);
                gutter += label.style.apply(repeat(c.hbar, saturating_sub(max_gutter, index)));
                gutter += label.style.apply(c.rarrow);
                arrow = true;
                break;
            }
            gutter += passes_by(line, label) ? label.style.apply(c.vbar) : " ";
            ++index;
        }
        out += gutter;
        out.append((arrow ? 1U : 3U) + saturating_sub(max_gutter, count_characters(gutter)), ' ');
    }

    /** @brief The same under a line of source code, where the text of a label can begin. */
    void render_label_gutter(std::string& out, const Position& position, LabelLine label_line) const {
        const std::size_t max_gutter = position.max_gutter;
        if (max_gutter == 0) {
            return;
        }
        const ThemeCharacters& c = characters();
        std::size_t columns = 0; // without the escape codes
        std::size_t index = 0;
        for (const FancySpan* near : position.labels) {
            const FancySpan& label = *near;
            if (!applies_to_gutter(position.line, label)) {
                continue;
            }
            if (!is_within(position.line, label) && ends(position.line, label)) {
                const std::size_t length = saturating_sub(max_gutter, index) + 2;
                if (label_line == LabelLine::Rest) {
                    out.append(length, ' ');
                } else {
                    out += label.style.apply(c.lbot);
                    out += label.style.apply(repeat(c.hbar, length - (label_line == LabelLine::First ? 1 : 0)));
                }
                columns += length + 1;
                break;
            }
            out += label.style.apply(c.vbar);
            ++columns;
            ++index;
        }
        out.append(saturating_sub(max_gutter + 3, columns), ' ');
    }

    /** @brief A line of source code, with spaces for its tabs, painted by the highlighter. */
    void render_line_text(std::string& out, std::string_view text, const std::vector<StyledSpan>& spans) const {
        const Style plain;
        const Style* current = &plain;
        auto span = spans.begin();
        unicode::VisualColumns columns(options_.tab_width_);
        for (std::size_t i = 0; i < text.size();) {
            while (span != spans.end() && end_of(span->span) <= i) {
                ++span;
            }
            const Style& style = span != spans.end() && span->span.offset() <= i ? span->style : plain;
            out += transition(*current, style);
            current = &style;
            const unicode::Decoded d = unicode::decode(text, i);
            const std::size_t width = columns.next(d.c);
            if (d.c == U'\t') {
                out.append(width, ' ');
            } else {
                out += text.substr(i, d.size);
            }
            i += d.size;
        }
        out += current->suffix();
        out += '\n';
    }

    /**
     * @brief The column of an offset in a line.
     *
     * @param line the line.
     * @param offset an offset in it, or in its line end, which is one column after the text.
     * @param start for an offset inside a character, whether to give the column before it, or after it.
     */
    [[nodiscard]] std::size_t visual_offset(const Line& line, std::size_t offset, bool start) const noexcept {
        const std::size_t index = saturating_sub(offset, line.offset);
        unicode::VisualColumns columns(options_.tab_width_);
        for (std::size_t i = 0; i < line.text.size() && i < index;) {
            const unicode::Decoded d = unicode::decode(line.text, i);
            i += d.size;
            if (i > index && start) {
                break;
            }
            columns.next(d.c);
        }
        return columns.column() + (index > line.text.size() ? 1 : 0);
    }

    /** @brief The underlines of the labels that are on one line, and their texts. */
    void render_single_line_labels(std::string& out, const Position& position,
                                   const std::vector<const FancySpan*>& labels) const {
        const ThemeCharacters& c = characters();
        std::vector<std::size_t> bars; // the column of the line to each label's text
        std::size_t highest = 0;       // the column after the underlines so far
        for (const FancySpan* label : labels) {
            const std::size_t start = std::max(visual_offset(position.line, label->offset(), true), highest);
            const std::size_t end =
                label->len() == 0 ? start + 1 : std::max(visual_offset(position.line, label->end(), false), start + 1);
            const std::size_t bar = (start + end) / 2;
            const std::string& middle = label->len() == 0 ? c.uarrow : label->label.has_value() ? c.underbar : c.underline;
            out += label->style.apply(std::string(start - highest, ' ') + repeat(c.underline, bar - start) + middle +
                                      repeat(c.underline, end - bar - 1));
            highest = end;
            bars.push_back(bar);
        }
        out += '\n';

        // From right to left, so that the lines to the texts on the left can pass.
        for (std::size_t i = labels.size(); i-- > 0;) {
            if (!labels[i]->label.has_value()) {
                continue;
            }
            const std::vector<std::string>& texts = *labels[i]->label;
            for (const std::string& text : texts) {
                const LabelLine label_line = texts.size() == 1      ? LabelLine::Only
                                             : &text == &texts[0] ? LabelLine::First
                                                                  : LabelLine::Rest;
                render_label_text(out, position, labels, bars, *labels[i], text, label_line);
            }
        }
    }

    /** @brief One line of the text of a label that is on one line. */
    void render_label_text(std::string& out, const Position& position, const std::vector<const FancySpan*>& labels,
                           const std::vector<std::size_t>& bars, const FancySpan& label, std::string_view text,
                           LabelLine label_line) const {
        const ThemeCharacters& c = characters();
        render_no_number(out, position.number_width);
        render_label_gutter(out, position, LabelLine::Only);
        std::size_t column = 0;
        for (std::size_t i = 0; i < labels.size(); ++i) {
            for (; column < bars[i]; ++column) {
                out += ' ';
            }
            // Two labels with the same span and text are one here.
            if (labels[i]->span != label.span || *labels[i]->text != *label.text) {
                out += labels[i]->style.apply(c.vbar);
                ++column;
                continue;
            }
            std::string line;
            switch (label_line) {
            case LabelLine::Only:
                line = c.lbot + c.hbar + c.hbar;
                break;
            case LabelLine::First:
                line = c.lbot + c.hbar + c.rcross;
                break;
            case LabelLine::Rest:
                line = "  " + c.vbar;
                break;
            }
            line += ' ';
            line += text;
            out += label.style.apply(line) + '\n';
            return;
        }
    }

    /** @brief The text of a label over several lines, under the last of them. */
    void render_multi_line_end(std::string& out, const Position& position, const FancySpan& label) const {
        const ThemeCharacters& c = characters();
        const std::vector<std::string>& texts = *label.label;
        for (const std::string& text : texts) {
            const LabelLine label_line = texts.size() == 1      ? LabelLine::Only
                                         : &text == &texts[0] ? LabelLine::First
                                                              : LabelLine::Rest;
            render_no_number(out, position.number_width);
            render_label_gutter(out, position, label_line);
            out += label.style.apply(label_line == LabelLine::Only    ? c.hbar
                                     : label_line == LabelLine::First ? c.rcross
                                                                      : c.vbar);
            out += ' ' + text + '\n';
        }
    }

    const GraphicalReportHandler& options_;
    std::size_t width_;
    bool cause_chain_;
    bool footer_;
};

} // namespace detail

// --- options ------------------------------------------------------------------------------------

GraphicalReportHandler::GraphicalReportHandler() : GraphicalReportHandler(GraphicalTheme::detect()) {}
GraphicalReportHandler::GraphicalReportHandler(GraphicalTheme theme) : theme_(std::move(theme)) {}

GraphicalReportHandler GraphicalReportHandler::with_cause_chain() && {
    cause_chain_ = true;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::without_cause_chain() && {
    cause_chain_ = false;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_links(bool links) && {
    links_ = links ? LinkStyle::Link : LinkStyle::Text;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_urls(bool urls) && {
    if (!urls) {
        links_ = LinkStyle::None;
    } else if (links_ == LinkStyle::None) {
        links_ = LinkStyle::Link;
    }
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_link_display_text(std::string text) && {
    link_text_ = std::move(text);
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_theme(GraphicalTheme theme) && {
    theme_ = std::move(theme);
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_width(std::size_t width) && {
    width_ = width;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_wrap_lines(bool wrap_lines) && {
    wrap_lines_ = wrap_lines;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_break_words(bool break_words) && {
    break_words_ = break_words;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_word_separator(WordSeparator separator) && {
    separator_ = separator;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_word_splitter(WordSplitter splitter) && {
    splitter_ = splitter;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_footer(std::string footer) && {
    footer_ = std::move(footer);
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_context_lines(std::size_t lines) && {
    context_lines_ = lines;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_tab_width(std::size_t width) && {
    tab_width_ = width;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_show_related_as_nested(bool nested) && {
    related_as_nested_ = nested;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::with_primary_span_start() && {
    primary_span_start_ = true;
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::without_primary_span_start() && {
    primary_span_start_ = false;
    return std::move(*this);
}

GraphicalReportHandler
GraphicalReportHandler::with_syntax_highlighting(std::shared_ptr<const Highlighter> highlighter) && {
    highlighter_ = std::move(highlighter);
    return std::move(*this);
}

GraphicalReportHandler GraphicalReportHandler::without_syntax_highlighting() && {
    highlighter_ = nullptr;
    return std::move(*this);
}

// --- rendering ----------------------------------------------------------------------------------

void GraphicalReportHandler::render_report(std::string& out, DiagnosticRef diagnostic) const {
    std::string text;
    detail::GraphicalRenderer(*this).render_report(text, rendering::Level(diagnostic), diagnostic, nullptr);
    out += unicode::to_valid(text);
}

void GraphicalReportHandler::debug(DiagnosticRef diagnostic, std::string& out) const { render_report(out, diagnostic); }

} // namespace miette
