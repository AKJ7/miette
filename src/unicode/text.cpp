/**
 * @file text.cpp
 * @brief UTF-8 decoding, display width and grapheme clusters.
 */
#include "text.hpp"

#include "tables.hpp"

namespace miette::unicode {

// --- UTF-8 --------------------------------------------------------------------------------------

Decoded decode(std::string_view text, std::size_t offset) noexcept {
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned char first = byte(offset);
    if (first < 0x80) {
        return {first, 1, true};
    }

    // The number of continuation bytes, and the range of the first one: narrower than 80..BF where
    // that would be an overlong form, a surrogate or past U+10FFFF.
    std::size_t rest = 0;
    unsigned char low = 0x80;
    unsigned char high = 0xBF;
    char32_t c = 0;
    if (first >= 0xC2 && first <= 0xDF) {
        rest = 1;
        c = first & 0x1FU;
    } else if (first >= 0xE0 && first <= 0xEF) {
        rest = 2;
        c = first & 0x0FU;
        if (first == 0xE0) {
            low = 0xA0;
        }
        if (first == 0xED) {
            high = 0x9F;
        }
    } else if (first >= 0xF0 && first <= 0xF4) {
        rest = 3;
        c = first & 0x07U;
        if (first == 0xF0) {
            low = 0x90;
        }
        if (first == 0xF4) {
            high = 0x8F;
        }
    } else {
        return {replacement, 1, false};
    }

    for (std::size_t i = 1; i <= rest; ++i) {
        if (offset + i >= text.size() || byte(offset + i) < low || byte(offset + i) > high) {
            return {replacement, i, false}; // the bytes that fit so far are one replacement
        }
        c = (c << 6U) | (byte(offset + i) & 0x3FU);
        low = 0x80;
        high = 0xBF;
    }
    return {c, rest + 1, true};
}

std::string to_valid(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t offset = 0; offset < text.size();) {
        const Decoded d = decode(text, offset);
        result += d.valid ? text.substr(offset, d.size) : std::string_view("\xEF\xBF\xBD");
        offset += d.size;
    }
    return result;
}

bool is_whitespace(char32_t c) noexcept {
    return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

std::string_view trim_end(std::string_view text) noexcept {
    std::size_t end = 0; // after the last character that isn't whitespace
    for (std::size_t offset = 0; offset < text.size();) {
        const Decoded d = decode(text, offset);
        offset += d.size;
        if (!is_whitespace(d.c)) {
            end = offset;
        }
    }
    return text.substr(0, end);
}

// --- width --------------------------------------------------------------------------------------

std::size_t skip_escape(std::string_view text, std::size_t offset) noexcept {
    ++offset; // the escape
    if (offset >= text.size()) {
        return offset;
    }
    const char kind = text[offset];
    offset += decode(text, offset).size;
    if (kind == '[') { // a control sequence ends with a byte from @ to ~
        while (offset < text.size()) {
            const char c = text[offset++];
            if (c >= '\x40' && c <= '\x7E') {
                break;
            }
        }
    } else if (kind == ']') { // an operating system command ends with BEL or ESC \.
        for (char last = kind; offset < text.size();) {
            const char c = text[offset++];
            if (c == '\x07' || (c == '\\' && last == '\x1B')) {
                break;
            }
            last = c;
        }
    }
    return offset;
}

std::size_t display_width(std::string_view text) noexcept {
    std::size_t width = 0;
    for (std::size_t offset = 0; offset < text.size();) {
        if (text[offset] == '\x1B') {
            offset = skip_escape(text, offset);
            continue;
        }
        const Decoded d = decode(text, offset);
        width += char_width(d.c);
        offset += d.size;
    }
    return width;
}

std::size_t string_width(std::string_view text) noexcept {
    std::size_t width = 0;
    for (std::size_t start = 0; start < text.size();) {
        const std::size_t end = next_grapheme(text, start);
        const Decoded first = decode(text, start);
        const bool pictographic = grapheme_class(first.c) == GraphemeClass::ExtendedPictographic ||
                                  (first.c >= U'0' && first.c <= U'9') || first.c == U'#' || first.c == U'*';
        if (first.c != U'\r' && first.c != U'\n' && (first.c < 0x20 || (first.c >= 0x7F && first.c < 0xA0))) {
            ++width;
        } else if (pictographic && text.substr(start + first.size, end - start - first.size).starts_with("\xEF\xB8\x8F")) {
            width += 2; // U+FE0F asks for an emoji
        } else if (char_width(first.c) == 2) {
            width += 2; // what follows is drawn on it
        } else {
            for (std::size_t i = start; i < end;) {
                const Decoded d = decode(text, i);
                width += d.c == U'\r' && i + 1 == end ? 1 : char_width(d.c);
                i += d.size;
            }
        }
        start = end;
    }
    return width;
}

std::size_t VisualColumns::next(char32_t c) noexcept {
    std::size_t width = 0;
    if (escaped_) {
        escaped_ = c != U'm';
    } else if (c == U'\x1B') {
        escaped_ = true;
    } else if (c == U'\t') {
        width = tab_width_ == 0 ? 0 : tab_width_ - column_ % tab_width_;
    } else {
        width = char_width(c);
    }
    column_ += width;
    return width;
}

std::size_t display_width(std::string_view text, std::size_t tab_width, std::size_t start_column) noexcept {
    VisualColumns columns(tab_width, start_column);
    for (std::size_t offset = 0; offset < text.size();) {
        const Decoded d = decode(text, offset);
        columns.next(d.c);
        offset += d.size;
    }
    return columns.column() - start_column;
}

// --- grapheme clusters --------------------------------------------------------------------------

namespace {

/** @brief Whether the class is one of the three that Unicode calls Extend. */
constexpr bool is_extend(GraphemeClass c) noexcept {
    return c == GraphemeClass::Extend || c == GraphemeClass::ExtendLinker || c == GraphemeClass::ExtendIndic;
}

/** @brief Whether the class is a line end or a control character, which are always alone. */
constexpr bool is_control(GraphemeClass c) noexcept {
    return c == GraphemeClass::CR || c == GraphemeClass::LF || c == GraphemeClass::Control;
}

/** @brief What came before in the cluster, for the rules that look at more than one character. */
struct ClusterState {
    std::size_t regional_indicators = 0; ///< In a row, up to the last character.
    bool emoji = false;                  ///< An emoji and then only Extend (or a joiner at the end).
    bool consonant = false;              ///< A consonant and then only linkers and marks.
    bool linker = false;                 ///< One of those was a linker.

    /** @brief Adds a character of the cluster. */
    constexpr void add(GraphemeClass c) noexcept {
        regional_indicators = c == GraphemeClass::RegionalIndicator ? regional_indicators + 1 : 0;
        emoji = c == GraphemeClass::ExtendedPictographic || (emoji && (is_extend(c) || c == GraphemeClass::ZWJ));
        if (c == GraphemeClass::Consonant) {
            consonant = true;
            linker = false;
        } else if (c == GraphemeClass::ExtendLinker) {
            linker = consonant;
        } else if (c != GraphemeClass::ExtendIndic && c != GraphemeClass::ZWJ) {
            consonant = linker = false;
        }
    }
};

/** @brief Whether a cluster goes on from a character of class `a` to one of class `b`. The names are UAX #29's. */
constexpr bool joins(GraphemeClass a, GraphemeClass b, const ClusterState& state) noexcept {
    using enum GraphemeClass;
    if (a == CR && b == LF) { // GB3
        return true;
    }
    if (is_control(a) || is_control(b)) { // GB4, GB5
        return false;
    }
    if ((a == L && (b == L || b == V || b == LV || b == LVT)) || // GB6
        ((a == LV || a == V) && (b == V || b == T)) ||           // GB7
        ((a == LVT || a == T) && b == T)) {                      // GB8
        return true;
    }
    return is_extend(b) || b == ZWJ || b == SpacingMark || a == Prepend ||                      // GB9, GB9a, GB9b
           (b == Consonant && state.linker) ||                                                  // GB9c
           (a == ZWJ && b == ExtendedPictographic && state.emoji) ||                            // GB11
           (a == RegionalIndicator && b == RegionalIndicator && state.regional_indicators % 2 == 1); // GB12, GB13
}

} // namespace

std::size_t next_grapheme(std::string_view text, std::size_t offset) noexcept {
    const Decoded first = decode(text, offset);
    GraphemeClass last = grapheme_class(first.c);
    ClusterState state;
    state.add(last);
    offset += first.size;
    while (offset < text.size()) {
        const Decoded d = decode(text, offset);
        const GraphemeClass c = grapheme_class(d.c);
        if (!joins(last, c, state)) {
            break;
        }
        state.add(c);
        last = c;
        offset += d.size;
    }
    return offset;
}

} // namespace miette::unicode
