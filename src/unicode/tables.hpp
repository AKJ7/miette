/**
 * @file tables.hpp
 * @brief The Unicode properties the renderer needs, looked up in generated tables. Not API.
 */
#pragma once

#include <cstddef>

namespace miette::unicode {

/**
 * @brief What a character is to the rules that find grapheme clusters: its Grapheme_Cluster_Break,
 * with the classes of rules 9c (Indic conjuncts) and 11 (emoji) added.
 */
enum class GraphemeClass : unsigned char {
    Other,
    CR,
    LF,
    Control,
    Extend,
    ZWJ,
    RegionalIndicator,
    Prepend,
    SpacingMark,
    L,
    V,
    T,
    LV,
    LVT,
    ExtendedPictographic,
    Consonant,
    ExtendLinker, ///< `Extend`, and joins two consonants.
    ExtendIndic,  ///< `Extend`, and may be between a consonant and a linker.
};

/** @brief The Line_Break classes of UAX #14, in the order the pair table is indexed by. */
enum class LineBreakClass : unsigned char {
    // clang-format off
    BK, CR, LF, CM, NL, SG, WJ, ZW, GL, SP, ZWJ, B2, BA, BB, HY, CB, CL, CP, EX, IN, NS, OP,
    QU, IS, NU, PO, PR, SY, AI, AL, CJ, EB, EM, H2, H3, HL, ID, JL, JV, JT, RI, SA, XX,
    // clang-format on
};

/**
 * @brief The columns a character takes in a terminal, as the `unicode-width` crate counts them.
 *
 * @param c the character.
 * @return 0 for control characters and marks drawn on another character, 2 for wide ones, 1 for most
 * others. Characters of ambiguous width have 1.
 */
[[nodiscard]] std::size_t char_width(char32_t c) noexcept;

/** @brief The character's class for grapheme clusters. */
[[nodiscard]] GraphemeClass grapheme_class(char32_t c) noexcept;

/** @brief The character's class for line breaks. */
[[nodiscard]] LineBreakClass line_break_class(char32_t c) noexcept;

/** @brief Whether the character is a letter or a number: Rust's `char::is_alphanumeric`. */
[[nodiscard]] bool is_alphanumeric(char32_t c) noexcept;

} // namespace miette::unicode
