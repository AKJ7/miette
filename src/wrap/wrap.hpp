/**
 * @file wrap.hpp
 * @brief Wraps text to the terminal's width: the part of the Rust crate `textwrap` that miette uses.
 * Not API.
 */
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace miette::wrap {

/** @brief Where a line can be broken. */
enum class WordSeparator {
    AsciiSpace,             ///< After spaces only.
    UnicodeBreakProperties, ///< Wherever Unicode allows it, such as between CJK characters. miette's default.
};

/** @brief Where a word can be split. */
enum class WordSplitter {
    NoHyphenation,  ///< Nowhere.
    HyphenSplitter, ///< After the hyphens it has, between letters or numbers. miette's default.
};

/** @brief How to wrap. */
struct Options {
    std::size_t width;                  ///< The columns of a line, with its indentation.
    std::string_view initial_indent;    ///< Put before the first line.
    std::string_view subsequent_indent; ///< Put before the other lines.
    bool break_words = true;            ///< Whether to break words that are longer than a line.
    WordSeparator word_separator = WordSeparator::UnicodeBreakProperties;
    WordSplitter word_splitter = WordSplitter::HyphenSplitter;
};

/**
 * @brief Wraps and indents a text: `textwrap::fill`.
 *
 * Escape sequences take no columns and aren't broken. Line ends in the text are kept. The spaces a
 * line is broken at are removed.
 *
 * @param text the text; bytes that aren't UTF-8 become U+FFFD.
 * @param options the width, the indentation and where to break.
 * @return the lines, separated by `\n`.
 */
[[nodiscard]] std::string fill(std::string_view text, const Options& options);

/**
 * @brief Indents a text without wrapping it: what miette does when wrapping is off.
 *
 * Blank lines get the indentation without the spaces at its end.
 *
 * @param text the text; bytes that aren't UTF-8 become U+FFFD.
 * @param options the indentation; the rest isn't used.
 * @return the indented lines, with a line end at the end if the text has one.
 */
[[nodiscard]] std::string indent(std::string_view text, const Options& options);

} // namespace miette::wrap
