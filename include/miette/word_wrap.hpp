/**
 * @file word_wrap.hpp
 * @brief Where report handlers may break the lines of a text that is too long: `WordSeparator` and
 * `WordSplitter`.
 */
#pragma once

namespace miette {

/** @brief Where a line can be broken. */
enum class WordSeparator {
    AsciiSpace,             ///< After spaces only.
    UnicodeBreakProperties, ///< Wherever Unicode allows it, such as between CJK characters. The default.
};

/** @brief Where a word can be split. */
enum class WordSplitter {
    NoHyphenation,  ///< Nowhere.
    HyphenSplitter, ///< After the hyphens it has, between letters or numbers. The default.
};

} // namespace miette
