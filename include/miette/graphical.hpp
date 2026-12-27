/**
 * @file graphical.hpp
 * @brief `GraphicalReportHandler`, which draws a diagnostic with its source code, like a compiler does.
 *
 * @code
 * std::string out;
 * miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor())
 *     .with_width(80)
 *     .render_report(out, report);
 * @endcode
 */
#pragma once

#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "highlighter.hpp"
#include "report_handler.hpp"
#include "theme.hpp"
#include "word_wrap.hpp"

namespace miette {

namespace detail {
class GraphicalRenderer;
} // namespace detail

/**
 * @brief Draws a diagnostic: the code, the message and its causes, the labelled source code, the help and
 * the related diagnostics.
 *
 * What it writes is what Rust's miette writes for the same diagnostic and options. It doesn't ask what the
 * terminal can show, except for the default theme: `MietteHandler` does.
 */
class MIETTE_EXPORT GraphicalReportHandler final : public ReportHandler {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @brief A handler with the theme `GraphicalTheme::detect()`. */
    GraphicalReportHandler();
    /** @param theme how reports look. */
    explicit GraphicalReportHandler(GraphicalTheme theme);

    // --- options --------------------------------------------------------------------------------

    /** @brief Shows the causes of a diagnostic. The default. */
    [[nodiscard]] GraphicalReportHandler with_cause_chain() &&;
    /** @brief Leaves out the causes of a diagnostic. */
    [[nodiscard]] GraphicalReportHandler without_cause_chain() &&;
    /**
     * @brief Sets how URLs are shown.
     *
     * @param links whether as a link the terminal opens (the default), or as text after the code.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_links(bool links) &&;
    /**
     * @brief Sets whether URLs are shown.
     *
     * @param urls whether they are; they are by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_urls(bool urls) &&;
    /**
     * @brief Sets the text of links.
     *
     * @param text the text; `(link)` by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_link_display_text(std::string text) &&;
    /**
     * @brief Sets the theme.
     *
     * @param theme how reports look.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_theme(GraphicalTheme theme) &&;
    /**
     * @brief Sets the width texts are wrapped to. Source code isn't wrapped.
     *
     * @param width the columns; 200 by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_width(std::size_t width) &&;
    /**
     * @brief Sets whether texts are wrapped.
     *
     * @param wrap_lines whether they are; they are by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_wrap_lines(bool wrap_lines) &&;
    /**
     * @brief Sets whether a word that is longer than a line is broken.
     *
     * @param break_words whether it is; it is by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_break_words(bool break_words) &&;
    /**
     * @brief Sets where lines can be broken.
     *
     * @param separator the places; `UnicodeBreakProperties` by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_word_separator(WordSeparator separator) &&;
    /**
     * @brief Sets where words can be split.
     *
     * @param splitter the places; `HyphenSplitter` by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_word_splitter(WordSplitter splitter) &&;
    /**
     * @brief Sets a text to put under every report.
     *
     * @param footer the text; none by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_footer(std::string footer) &&;
    /**
     * @brief Sets how much source code is shown around the labels.
     *
     * @param lines the lines before and after; 1 by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_context_lines(std::size_t lines) &&;
    /**
     * @brief Sets how wide tabs in source code are.
     *
     * @param width the columns between tab stops; 4 by default. With 0, tabs are removed.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_tab_width(std::size_t width) &&;
    /**
     * @brief Sets where related diagnostics are shown.
     *
     * @param nested whether under the diagnostic they belong to, like causes; after it by default.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_show_related_as_nested(bool nested) &&;
    /** @brief Shows the line and column of the primary label next to the source's name. The default. */
    [[nodiscard]] GraphicalReportHandler with_primary_span_start() &&;
    /** @brief Shows only the source's name above the source code. */
    [[nodiscard]] GraphicalReportHandler without_primary_span_start() &&;
    /**
     * @brief Colors source code.
     *
     * @param highlighter for example a `SyntaxHighlighter`. It paints whether or not the theme has colors: only
     * `MietteHandlerOpts` asks the terminal. Null for no highlighting.
     * @return the changed handler.
     */
    [[nodiscard]] GraphicalReportHandler with_syntax_highlighting(std::shared_ptr<const Highlighter> highlighter) &&;
    /**
     * @brief The same with a highlighter that isn't shared yet.
     *
     * @param highlighter the highlighter, copied or moved.
     * @return the changed handler.
     */
    template <class H>
        requires std::derived_from<std::remove_cvref_t<H>, Highlighter>
    [[nodiscard]] GraphicalReportHandler with_syntax_highlighting(H&& highlighter) && {
        return std::move(*this).with_syntax_highlighting(
            std::shared_ptr<const Highlighter>(std::make_shared<const std::remove_cvref_t<H>>(std::forward<H>(highlighter))));
    }
    /** @brief Leaves source code as it is. The default. */
    [[nodiscard]] GraphicalReportHandler without_syntax_highlighting() &&;

    // --- rendering ------------------------------------------------------------------------------

    /**
     * @brief Draws a diagnostic.
     *
     * It never fails. When a label isn't inside the source, it says so in place of the source code.
     *
     * @param out the drawing is appended to it, in UTF-8.
     * @param diagnostic the diagnostic, or a `Report`.
     */
    void render_report(std::string& out, DiagnosticRef diagnostic) const;

    /** @brief The same as `render_report`. */
    void debug(DiagnosticRef diagnostic, std::string& out) const override;

private:
    friend class detail::GraphicalRenderer;

    /** @brief How a diagnostic's URL is shown. */
    enum class LinkStyle {
        None,
        Link,
        Text,
    };

    GraphicalTheme theme_;
    LinkStyle links_ = LinkStyle::Link;
    std::string link_text_ = "(link)";
    std::optional<std::string> footer_;
    std::shared_ptr<const Highlighter> highlighter_; ///< Null for none.
    std::size_t width_ = 200;
    std::size_t context_lines_ = 1;
    std::size_t tab_width_ = 4;
    WordSeparator separator_ = WordSeparator::UnicodeBreakProperties;
    WordSplitter splitter_ = WordSplitter::HyphenSplitter;
    bool cause_chain_ = true;
    bool wrap_lines_ = true;
    bool break_words_ = true;
    bool primary_span_start_ = true;
    bool related_as_nested_ = false;
};

} // namespace miette
