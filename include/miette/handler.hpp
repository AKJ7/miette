/**
 * @file handler.hpp
 * @brief `MietteHandler`, the handler reports have by default, and `MietteHandlerOpts`, its options.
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
struct HandlerBuilder;
} // namespace detail

/** @brief When to use 24-bit colors instead of the terminal's own 16. */
enum class RgbColors {
    Always,    ///< Whenever there is color, even if the terminal doesn't say it can show them.
    Preferred, ///< When the terminal can show them.
    Never,     ///< Never: the user's terminal theme decides what the colors look like. The default.
};

/**
 * @brief The default handler: a `GraphicalReportHandler` for what standard error can show, or a
 * `NarratableReportHandler` if the user asks for one with the environment variable `NO_GRAPHICS`.
 *
 * `MietteHandlerOpts` makes one with other options.
 */
class MIETTE_EXPORT MietteHandler final : public ReportHandler {
public:
    /** @brief A handler with the default options. It asks what the terminal can show when it is used. */
    MietteHandler() noexcept = default;

    /** @brief Writes everything about a diagnostic. */
    void debug(DiagnosticRef diagnostic, std::string& out) const override;
    /** @brief Keeps the backtrace, to write it after the diagnostic. */
    void set_backtrace(std::shared_ptr<const Backtrace> backtrace) override;

private:
    friend struct detail::HandlerBuilder;

    explicit MietteHandler(std::unique_ptr<ReportHandler> inner) noexcept : inner_(std::move(inner)) {}

    std::unique_ptr<ReportHandler> inner_;       ///< Null for the default options.
    std::shared_ptr<const Backtrace> backtrace_; ///< Null for none.
};

/**
 * @brief The options of a `MietteHandler`. What isn't set depends on the terminal and the environment.
 *
 * @code
 * miette::MietteHandler handler = miette::MietteHandlerOpts().unicode(false).context_lines(3).build();
 * @endcode
 */
class MIETTE_EXPORT MietteHandlerOpts {
public:
    /** @brief Nothing set. */
    MietteHandlerOpts() = default;

    /** @brief Whether URLs are links the terminal opens, or text. By default, links if it can open them. */
    [[nodiscard]] MietteHandlerOpts terminal_links(bool links) &&;
    /** @brief Whether to draw with more than ASCII. By default, if the terminal can show it. */
    [[nodiscard]] MietteHandlerOpts unicode(bool unicode) &&;
    /** @brief Whether to use color. By default, if the terminal can show it. */
    [[nodiscard]] MietteHandlerOpts color(bool color) &&;
    /** @brief When to use 24-bit colors; `RgbColors::Never` by default. */
    [[nodiscard]] MietteHandlerOpts rgb_colors(RgbColors colors) &&;
    /** @brief The theme, instead of one that follows from `unicode`, `color` and `rgb_colors`. */
    [[nodiscard]] MietteHandlerOpts graphical_theme(GraphicalTheme theme) &&;
    /** @brief The width texts are wrapped to; the terminal's by default, or 80. */
    [[nodiscard]] MietteHandlerOpts width(std::size_t width) &&;
    /** @brief See `GraphicalReportHandler::with_wrap_lines`. */
    [[nodiscard]] MietteHandlerOpts wrap_lines(bool wrap_lines) &&;
    /** @brief See `GraphicalReportHandler::with_break_words`. */
    [[nodiscard]] MietteHandlerOpts break_words(bool break_words) &&;
    /** @brief See `GraphicalReportHandler::with_word_separator`. */
    [[nodiscard]] MietteHandlerOpts word_separator(WordSeparator separator) &&;
    /** @brief See `GraphicalReportHandler::with_word_splitter`. */
    [[nodiscard]] MietteHandlerOpts word_splitter(WordSplitter splitter) &&;
    /** @brief The lines of source code to show around the labels; 1 by default. */
    [[nodiscard]] MietteHandlerOpts context_lines(std::size_t lines) &&;
    /** @brief See `GraphicalReportHandler::with_tab_width`. */
    [[nodiscard]] MietteHandlerOpts tab_width(std::size_t width) &&;
    /** @brief Shows the causes of a diagnostic. The default. */
    [[nodiscard]] MietteHandlerOpts with_cause_chain() &&;
    /** @brief Leaves out the causes of a diagnostic. */
    [[nodiscard]] MietteHandlerOpts without_cause_chain() &&;
    /** @brief Shows related diagnostics after the one they belong to. The default. */
    [[nodiscard]] MietteHandlerOpts show_related_errors_as_siblings() &&;
    /** @brief Shows related diagnostics under the one they belong to, like causes. */
    [[nodiscard]] MietteHandlerOpts show_related_errors_as_nested() &&;
    /** @brief A text to put under every report. */
    [[nodiscard]] MietteHandlerOpts footer(std::string footer) &&;
    /** @brief Whether to draw, whatever `NO_GRAPHICS` says; otherwise the report is in words. */
    [[nodiscard]] MietteHandlerOpts force_graphical(bool force) &&;
    /** @brief Whether to describe in words, whatever `NO_GRAPHICS` and `force_graphical` say; otherwise to draw. */
    [[nodiscard]] MietteHandlerOpts force_narrated(bool force) &&;

    /**
     * @brief Colors source code, unless `color` is off or, when that isn't set, the terminal shows no color.
     *
     * @param highlighter for example a `SyntaxHighlighter`. Null for no highlighting.
     * @return the changed options.
     */
    [[nodiscard]] MietteHandlerOpts with_syntax_highlighting(std::shared_ptr<const Highlighter> highlighter) &&;
    /**
     * @brief The same with a highlighter that isn't shared yet.
     *
     * @param highlighter the highlighter, copied or moved.
     * @return the changed options.
     */
    template <class H>
        requires std::derived_from<std::remove_cvref_t<H>, Highlighter>
    [[nodiscard]] MietteHandlerOpts with_syntax_highlighting(H&& highlighter) && {
        return std::move(*this).with_syntax_highlighting(
            std::shared_ptr<const Highlighter>(std::make_shared<const std::remove_cvref_t<H>>(std::forward<H>(highlighter))));
    }
    /** @brief Leaves source code as it is. The default. */
    [[nodiscard]] MietteHandlerOpts without_syntax_highlighting() &&;

    /** @brief The handler. This asks the terminal and the environment about what wasn't set. */
    [[nodiscard]] MietteHandler build() &&;

private:
    friend struct detail::HandlerBuilder;

    std::optional<bool> links_;
    std::optional<bool> unicode_;
    std::optional<bool> color_;
    RgbColors rgb_colors_ = RgbColors::Never;
    std::optional<GraphicalTheme> theme_;
    std::optional<std::size_t> width_;
    std::optional<bool> wrap_lines_;
    std::optional<bool> break_words_;
    std::optional<WordSeparator> separator_;
    std::optional<WordSplitter> splitter_;
    std::optional<std::size_t> context_lines_;
    std::optional<std::size_t> tab_width_;
    std::optional<bool> cause_chain_;
    std::optional<bool> related_as_nested_;
    std::optional<std::string> footer_;
    std::optional<bool> force_graphical_;
    std::optional<bool> force_narrated_;
    std::shared_ptr<const Highlighter> highlighter_;
};

} // namespace miette
