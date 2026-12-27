/**
 * @file highlighter.hpp
 * @brief Colors for the source code in graphical reports: `Highlighter`, for one of your own, and
 * `SyntaxHighlighter`, which knows common languages.
 *
 * @code
 * miette::MietteHandlerOpts().with_syntax_highlighting(miette::SyntaxHighlighter()).build();
 * @endcode
 */
#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "source_code.hpp"
#include "source_span.hpp"
#include "theme.hpp"

namespace miette {

// --- the interface ------------------------------------------------------------------------------

/** @brief A part of a line, and how to paint it. */
struct StyledSpan {
    SourceSpan span; ///< Where it is in the line, in bytes.
    Style style{};   ///< How it looks.

    /** @brief Whether both are the same. */
    friend bool operator==(const StyledSpan&, const StyledSpan&) = default;
};

/** @brief Highlights the lines of one snippet, from top to bottom. */
class MIETTE_EXPORT HighlighterState {
public:
    virtual ~HighlighterState();

    /**
     * @brief Highlights the next line.
     *
     * @param line the line, without its line end. It may be any bytes, not only UTF-8.
     * @return the parts to paint, in order. What is between them, and what overlaps an earlier one or isn't in the
     * line, isn't painted.
     */
    [[nodiscard]] virtual std::vector<StyledSpan> highlight_line(std::string_view line) = 0;

protected:
    HighlighterState() = default;
    HighlighterState(const HighlighterState&) = default;
    HighlighterState(HighlighterState&&) = default;
    HighlighterState& operator=(const HighlighterState&) = default;
    HighlighterState& operator=(HighlighterState&&) = default;
};

/**
 * @brief Highlights source code: Rust's trait of the same name.
 *
 * It only changes the color of the source: underlines and the texts of labels keep theirs. It may be used by several
 * threads at once.
 */
class MIETTE_EXPORT Highlighter {
public:
    virtual ~Highlighter();

    /**
     * @brief Starts a snippet.
     *
     * @param source the snippet, to find out the language. Its lines are passed to the state later.
     * @return the state, which is used while the highlighter and the snippet exist; or null, to paint nothing.
     */
    [[nodiscard]] virtual std::unique_ptr<HighlighterState> start_highlighter_state(const SpanContents& source) const = 0;

protected:
    Highlighter() = default;
    Highlighter(const Highlighter&) = default;
    Highlighter(Highlighter&&) = default;
    Highlighter& operator=(const Highlighter&) = default;
    Highlighter& operator=(Highlighter&&) = default;
};

/** @brief Paints nothing: what reports have by default. */
class MIETTE_EXPORT BlankHighlighter final : public Highlighter {
public:
    [[nodiscard]] std::unique_ptr<HighlighterState> start_highlighter_state(const SpanContents& source) const override;
};

// --- the built-in one ---------------------------------------------------------------------------

/** @brief The styles of a `SyntaxHighlighter`. */
struct MIETTE_EXPORT SyntaxStyles {
    Style keyword{};     ///< Keywords, built-in types and constants, and preprocessor directives.
    Style string{};      ///< Strings and characters.
    Style number{};      ///< Numbers.
    Style comment{};     ///< Comments.
    Style key{};         ///< Keys and table names in TOML, YAML and JSON; variables in a shell script.
    Style punctuation{}; ///< Operators, brackets and separators.

    /** @brief The terminal's 16 colors, which follow the user's terminal theme. */
    [[nodiscard]] static SyntaxStyles ansi();
    /** @brief 24-bit colors, for a dark background. */
    [[nodiscard]] static SyntaxStyles rgb();

    /** @brief Whether every style is the same. */
    friend bool operator==(const SyntaxStyles&, const SyntaxStyles&) = default;
};

/**
 * @brief Highlights C, C++, Rust, Python, shell scripts, TOML, YAML and JSON.
 *
 * The language is the source's (`NamedSource::with_language`), or else follows from the extension of its name, or
 * from a `#!` in the first line. Source code in another language isn't painted.
 *
 * It reads words, not grammar, and sees no more than the lines that are shown. When they start inside a comment such as
 * C's, it notices that from the comment's end; when they start inside a string of several lines, it can't.
 */
class MIETTE_EXPORT SyntaxHighlighter final : public Highlighter {
public:
    /** @brief A highlighter with the terminal's 16 colors. */
    SyntaxHighlighter();
    /** @param styles the colors. */
    explicit SyntaxHighlighter(SyntaxStyles styles);

    [[nodiscard]] std::unique_ptr<HighlighterState> start_highlighter_state(const SpanContents& source) const override;

private:
    SyntaxStyles styles_;
};

} // namespace miette
