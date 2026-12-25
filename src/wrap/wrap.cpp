/**
 * @file wrap.cpp
 * @brief Wraps text, step by step like the Rust crate textwrap 0.16.1 (MIT License, Copyright (c)
 * 2016 Martin Geisler): find the words, split them at hyphens, break the ones that are too long, and
 * put as many on each line as fit.
 */
#include "wrap.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <vector>

#include "../unicode/tables.hpp"
#include "../unicode/text.hpp"

namespace miette::wrap {
namespace {

using unicode::Decoded;
using unicode::decode;
using unicode::display_width;
using unicode::skip_escape;

/** @brief The text without the spaces (and only those) at its end. */
std::string_view trim_spaces(std::string_view text) noexcept {
    return text.substr(0, text.find_last_not_of(' ') + 1); // npos + 1 is 0
}

/** @brief A part of a line that stays together, and the spaces after it. */
struct Word {
    std::string_view word;
    std::string_view whitespace;
    std::size_t width;

    /** @brief Separates a word from the spaces at its end. */
    static Word from(std::string_view text) noexcept {
        const std::string_view word = trim_spaces(text);
        return {word, text.substr(word.size()), display_width(word)};
    }
};

// --- finding words ------------------------------------------------------------------------------

/** @brief The words of a line, each with all the spaces after it. */
std::vector<Word> words_at_spaces(std::string_view line) {
    std::vector<Word> words;
    std::size_t start = 0;
    for (std::size_t i = 1; i < line.size(); ++i) {
        if (line[i - 1] == ' ' && line[i] != ' ') {
            words.push_back(Word::from(line.substr(start, i - start)));
            start = i;
        }
    }
    if (start < line.size()) {
        words.push_back(Word::from(line.substr(start)));
    }
    return words;
}

/** @brief The parts of a line between the places Unicode allows a break. */
std::vector<Word> words_at_breaks(std::string_view line) {
    // Escape sequences would allow breaks of their own, so the breaks are found in a copy without
    // them, and `offsets` says where each offset of the copy is in the line.
    struct Offset {
        std::size_t line;
        std::size_t stripped;
    };
    std::string stripped;
    std::vector<Offset> offsets;
    for (std::size_t i = 0; i < line.size();) {
        offsets.push_back({i, stripped.size()});
        if (line[i] == '\x1B') {
            i = skip_escape(line, i);
        } else {
            const std::size_t size = decode(line, i).size;
            stripped += line.substr(i, size);
            i += size;
        }
    }

    // Hyphens are the splitter's business, and soft hyphens would have to be drawn.
    std::vector<std::size_t> breaks = unicode::line_breaks(stripped);
    std::erase_if(breaks, [&](std::size_t i) {
        const std::string_view before = std::string_view(stripped).substr(0, i);
        return before.ends_with('-') || before.ends_with("\xC2\xAD");
    });
    if (!breaks.empty()) {
        // The last one is the end of the line, which is added below. After a hyphen it is gone
        // already, and textwrap removes the break before it: a line that ends in one keeps its last
        // two parts together.
        breaks.pop_back();
    }

    std::vector<Word> words;
    std::size_t start = 0;
    auto offset = offsets.begin();
    for (const std::size_t i : breaks) {
        offset = std::find_if(offset, offsets.end(), [i](const Offset& o) { return o.stripped == i; });
        if (offset == offsets.end()) {
            break;
        }
        words.push_back(Word::from(line.substr(start, offset->line - start)));
        start = offset->line;
        ++offset;
    }
    if (start < line.size()) {
        words.push_back(Word::from(line.substr(start)));
    }
    return words;
}

// --- splitting words ----------------------------------------------------------------------------

/** @brief Splits words after the hyphens that are between letters or numbers (not those of `--flag`). */
std::vector<Word> split_at_hyphens(const std::vector<Word>& words) {
    std::vector<Word> parts;
    for (const Word& word : words) {
        std::size_t start = 0;
        bool after_alphanumeric = false;
        for (std::size_t i = 0; i < word.word.size();) {
            const Decoded d = decode(word.word, i);
            i += d.size;
            if (d.c == U'-' && after_alphanumeric && i < word.word.size() &&
                unicode::is_alphanumeric(decode(word.word, i).c)) {
                const std::string_view part = word.word.substr(start, i - start);
                parts.push_back({part, {}, display_width(part)});
                start = i;
            }
            after_alphanumeric = unicode::is_alphanumeric(d.c);
        }
        const std::string_view part = word.word.substr(start);
        parts.push_back({part, word.whitespace, display_width(part)});
    }
    return parts;
}

/** @brief Breaks the words that are wider than a line into parts that aren't. */
std::vector<Word> break_long_words(const std::vector<Word>& words, std::size_t line_width) {
    std::vector<Word> parts;
    for (const Word& word : words) {
        if (word.width <= line_width) {
            parts.push_back(word);
            continue;
        }
        std::size_t start = 0;
        std::size_t width = 0;
        for (std::size_t i = 0; i < word.word.size();) {
            if (word.word[i] == '\x1B') {
                i = skip_escape(word.word, i);
                continue;
            }
            const Decoded d = decode(word.word, i);
            const std::size_t char_width = unicode::char_width(d.c);
            if (width > 0 && width + char_width > line_width) {
                parts.push_back({word.word.substr(start, i - start), {}, width});
                start = i;
                width = 0;
            }
            width += char_width;
            i += d.size;
        }
        if (start < word.word.size()) {
            parts.push_back({word.word.substr(start), word.whitespace, width});
        }
    }
    return parts;
}

// --- lines --------------------------------------------------------------------------------------

/**
 * @brief Puts as many words on each line as fit.
 *
 * @param words the words.
 * @param line_widths the width of the first line and of the others.
 * @return the words of each line; a word that is too wide has a line of its own.
 */
std::vector<std::span<const Word>> first_fit(std::span<const Word> words, const std::array<std::size_t, 2>& line_widths) {
    std::vector<std::span<const Word>> lines;
    std::size_t start = 0;
    std::size_t width = 0;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const std::size_t line_width = line_widths[lines.empty() ? 0 : 1];
        if (width + words[i].width > line_width && i > start) {
            lines.push_back(words.subspan(start, i - start));
            start = i;
            width = 0;
        }
        width += words[i].width + words[i].whitespace.size();
    }
    lines.push_back(words.subspan(start));
    return lines;
}

/** @brief `a - b`, or 0. */
constexpr std::size_t saturating_sub(std::size_t a, std::size_t b) noexcept { return a > b ? a - b : 0; }

/** @brief Wraps one line of the text and appends the lines it gives to `result`. */
void wrap_line(std::string_view line, const Options& options, std::string& result, bool& first) {
    const auto start_line = [&] {
        if (!first) {
            result += '\n';
        }
        result += first ? options.initial_indent : options.subsequent_indent;
        first = false;
    };

    // A short line without indentation needs no work. (Bytes, not columns, as in textwrap.)
    if (line.size() < options.width && (first ? options.initial_indent : options.subsequent_indent).empty()) {
        start_line();
        result += trim_spaces(line);
        return;
    }

    const std::array<std::size_t, 2> line_widths{
        saturating_sub(options.width, display_width(options.initial_indent)),
        saturating_sub(options.width, display_width(options.subsequent_indent))};
    std::vector<Word> words =
        options.word_separator == WordSeparator::AsciiSpace ? words_at_spaces(line) : words_at_breaks(line);
    if (options.word_splitter == WordSplitter::HyphenSplitter) {
        words = split_at_hyphens(words);
    }
    if (options.break_words) {
        words = break_long_words(words, line_widths[1]);
        if (!options.initial_indent.empty()) {
            // The words were broken to fit the other lines. With an empty word before them, the first
            // one can still move to the second line when it doesn't fit the first.
            words.insert(words.begin(), Word{{}, {}, 0});
        }
    }

    std::size_t offset = 0;
    for (const std::span<const Word> on_line : first_fit(words, line_widths)) {
        if (on_line.empty()) { // only for an empty line, which textwrap doesn't indent
            if (!first) {
                result += '\n';
            }
            first = false;
            continue;
        }
        std::size_t size = 0;
        for (const Word& word : on_line) {
            size += word.word.size() + word.whitespace.size();
        }
        start_line();
        result += line.substr(offset, size - on_line.back().whitespace.size());
        offset += size;
    }
}

} // namespace

std::string fill(std::string_view text, const Options& options) {
    const std::string valid = unicode::to_valid(text);
    std::string result;
    result.reserve(valid.size());
    bool first = true;
    for (std::string_view rest = valid;;) {
        const std::size_t end = rest.find('\n');
        wrap_line(rest.substr(0, end), options, result, first);
        if (end == std::string_view::npos) {
            return result;
        }
        rest.remove_prefix(end + 1);
    }
}

std::string indent(std::string_view text, const Options& options) {
    const std::string valid = unicode::to_valid(text);
    std::string result;
    result.reserve(valid.size());
    std::string_view line_indent = options.initial_indent;
    for (std::string_view rest = valid; !rest.empty();) {
        const std::size_t end = std::min(rest.find('\n'), rest.size());
        const std::string_view line = rest.substr(0, end);
        result += unicode::trim_end(line).empty() ? unicode::trim_end(line_indent) : line_indent;
        result += line;
        if (end < rest.size()) {
            result += '\n';
        }
        rest.remove_prefix(std::min(end + 1, rest.size()));
        line_indent = options.subsequent_indent;
    }
    return result;
}

} // namespace miette::wrap
