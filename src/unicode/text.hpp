/**
 * @file text.hpp
 * @brief UTF-8 decoding, display width, grapheme clusters and line break opportunities. Not API.
 *
 * Every function takes any bytes: what isn't UTF-8 is read as U+FFFD, and never fails.
 */
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace miette::unicode {

/** @brief The character that stands for bytes that aren't UTF-8. */
inline constexpr char32_t replacement = 0xFFFD;

// --- UTF-8 --------------------------------------------------------------------------------------

/** @brief A decoded character. */
struct Decoded {
    char32_t c;       ///< The character, or `replacement`.
    std::size_t size; ///< The bytes it takes, at least 1.
    bool valid;       ///< Whether the bytes were UTF-8.
};

/**
 * @brief Decodes the character at an offset.
 *
 * Bytes that aren't UTF-8 give one U+FFFD per maximal subpart, as Unicode recommends and Rust's
 * `String::from_utf8_lossy` does.
 *
 * @param text the text.
 * @param offset where the character starts, less than the text's size.
 */
[[nodiscard]] Decoded decode(std::string_view text, std::size_t offset) noexcept;

/** @brief The text with every sequence of bytes that isn't UTF-8 replaced by U+FFFD. */
[[nodiscard]] std::string to_valid(std::string_view text);

/** @brief Whether Rust's `char::is_whitespace` accepts the character. */
[[nodiscard]] bool is_whitespace(char32_t c) noexcept;

/** @brief The text without the whitespace at its end: Rust's `trim_end`. */
[[nodiscard]] std::string_view trim_end(std::string_view text) noexcept;

// --- width --------------------------------------------------------------------------------------

/**
 * @brief The end of the ANSI escape sequence that starts at an offset.
 *
 * @param text the text.
 * @param offset where an escape character is.
 * @return the offset after the sequence: a style (`ESC [ ... m`), a link (`ESC ] ... ESC \`), or the
 * escape and the character after it.
 */
[[nodiscard]] std::size_t skip_escape(std::string_view text, std::size_t offset) noexcept;

/** @brief The columns a text takes, without its escape sequences. Tabs count 0. */
[[nodiscard]] std::size_t display_width(std::string_view text) noexcept;

/**
 * @brief The columns the `unicode-width` crate gives a whole string: like `display_width`, but an emoji
 * sequence takes 2, and control characters, those of escape sequences included, take 1.
 *
 * The crate's rules for ligatures of a few scripts, such as Arabic, aren't here.
 */
[[nodiscard]] std::size_t string_width(std::string_view text) noexcept;

/**
 * @brief Counts the columns of a line of source code, character by character, with tabs.
 *
 * @code
 * VisualColumns columns(4);
 * for (char32_t c : line) underline.append(columns.next(c), '-');
 * @endcode
 */
class VisualColumns {
public:
    /**
     * @param tab_width a tab goes to the next multiple of it; with 0, tabs have no width.
     * @param column the column the text starts at.
     */
    explicit VisualColumns(std::size_t tab_width, std::size_t column = 0) noexcept
        : tab_width_(tab_width), column_(column) {}

    /** @brief The columns the next character takes. The characters of a style (`ESC [ ... m`) take none. */
    std::size_t next(char32_t c) noexcept;

    /** @brief The column after the characters so far. */
    [[nodiscard]] std::size_t column() const noexcept { return column_; }

private:
    std::size_t tab_width_;
    std::size_t column_;
    bool escaped_ = false; ///< Whether the last characters are an unfinished escape sequence.
};

/**
 * @brief The columns a text takes when it starts at a column, with tabs.
 *
 * @param text the text.
 * @param tab_width see `VisualColumns`.
 * @param start_column the column of its first character.
 */
[[nodiscard]] std::size_t display_width(std::string_view text, std::size_t tab_width, std::size_t start_column) noexcept;

// --- segmentation -------------------------------------------------------------------------------

/**
 * @brief The end of the extended grapheme cluster (what a reader sees as one character) that starts
 * at an offset: UAX #29.
 *
 * @param text the text.
 * @param offset where the cluster starts, less than the text's size.
 */
[[nodiscard]] std::size_t next_grapheme(std::string_view text, std::size_t offset) noexcept;

/**
 * @brief The offsets a line can be broken at: UAX #14, as the `unicode-linebreak` crate does it.
 *
 * @param text the text.
 * @return the offsets in order; the last is the text's size.
 */
[[nodiscard]] std::vector<std::size_t> line_breaks(std::string_view text);

} // namespace miette::unicode
