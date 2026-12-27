/**
 * @file syntax.cpp
 * @brief `SyntaxHighlighter`: one lexer for every language, which the tables in languages.cpp drive.
 */
#include <miette/highlighter.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

#include "languages.hpp"

namespace miette {

// Defined here and not in the classes, so the vtables are in one object file.
HighlighterState::~HighlighterState() = default;
Highlighter::~Highlighter() = default;

std::unique_ptr<HighlighterState> BlankHighlighter::start_highlighter_state(const SpanContents& /*source*/) const {
    return nullptr;
}

namespace {

using highlight::Keys;
using highlight::Language;
using highlight::RawStrings;
using highlight::StringRule;

bool is_space(char c) noexcept { return c == ' ' || c == '\t' || c == '\r'; }
bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
/** @brief Whether a word can have the byte; every byte that isn't ASCII counts as a letter. */
bool is_word(char c) noexcept {
    return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}

/** @brief What the lines so far leave open. */
struct Open {
    std::size_t comments = 0;         ///< How many block comments are around the next character.
    std::string closing;              ///< What ends the string that isn't closed; empty when there is none.
    bool escapes = false;             ///< Whether that string has escapes.
    bool several_lines = false;       ///< Whether that string can go on in the next line by itself.
    std::optional<std::size_t> scalar; ///< In YAML, the indentation of the key of the text block.
};

/** @brief Splits a line into its parts. */
class Lexer {
public:
    Lexer(const Language& language, const SyntaxStyles& styles, Open& open, std::string_view line) noexcept
        : language_(language), styles_(styles), open_(open), line_(line) {}

    std::vector<StyledSpan> run() {
        if (!continue_scalar()) {
            if (open_.comments > 0) {
                block_comment(0);
            } else if (!open_.closing.empty()) {
                finish_string(0);
            }
            line_start_ = at_ == 0;
            while (at_ < line_.size()) {
                next();
            }
        }
        return std::move(spans_);
    }

private:
    [[nodiscard]] char peek(std::size_t offset) const noexcept { return offset < line_.size() ? line_[offset] : '\0'; }
    [[nodiscard]] bool starts_with(std::string_view text) const noexcept {
        return !text.empty() && line_.substr(at_).starts_with(text);
    }

    /** @brief Paints from `begin` to `end`, and goes on there. */
    void paint(std::size_t begin, std::size_t end, const Style& style) {
        at_ = end;
        if (begin == end || style.is_plain()) {
            return;
        }
        if (!spans_.empty() && spans_.back().style == style && spans_.back().span.offset() + spans_.back().span.len() == begin) {
            spans_.back().span = SourceSpan(spans_.back().span.offset(), end - spans_.back().span.offset());
        } else {
            spans_.push_back({SourceSpan(begin, end - begin), style});
        }
    }

    /** @brief Reads the next part. */
    void next() {
        const char c = line_[at_];
        const bool first = std::exchange(line_start_, line_start_ && is_space(c));
        if (is_space(c)) {
            ++at_;
        } else if (language_.directives && first && c == '#') {
            directive();
        } else if (starts_with(language_.line_comment) &&
                   (!language_.comment_after_space || at_ == 0 || !is_part_of_word(line_[at_ - 1]))) {
            paint(at_, line_.size(), styles_.comment);
        } else if (language_.block_comments && starts_with("/*")) {
            open_.comments = 1;
            block_comment(2);
        } else if (language_.keys == Keys::Toml && first && c == '[') {
            table_name();
        } else if (language_.keys == Keys::Shell && c == '$') {
            variable();
        } else if (language_.keys == Keys::Shell && c == '\\') {
            at_ = std::min(at_ + 2, line_.size()); // the next character has no meaning
        } else if (raw_string() || quoted()) {
            // It is painted.
        } else if (is_digit(c) || (c == '.' && is_digit(peek(at_ + 1)) && (at_ == 0 || line_[at_ - 1] != '.'))) {
            number();
        } else if (is_word(c)) {
            word();
        } else if (language_.block_scalars && (c == '|' || c == '>') && is_scalar_header()) {
            open_.scalar = indentation();
            paint(at_, at_ + 1, styles_.punctuation);
        } else {
            in_value_ = in_value_ || c == '=';
            paint(at_, at_ + 1, styles_.punctuation);
        }
    }

    // --- comments -------------------------------------------------------------------------------

    /** @brief Whether a `#` after the character isn't a comment, where that matters. */
    [[nodiscard]] static bool is_part_of_word(char before) noexcept {
        return !is_space(before) && std::string_view(";&|()").find(before) == std::string_view::npos;
    }

    /** @brief The rest of a block comment, from `skip` characters after the current one. */
    void block_comment(std::size_t skip) {
        std::size_t i = at_ + skip;
        while (i < line_.size() && open_.comments > 0) {
            if (line_.substr(i).starts_with("*/")) {
                --open_.comments;
                i += 2;
            } else if (language_.nested_comments && line_.substr(i).starts_with("/*")) {
                ++open_.comments;
                i += 2;
            } else {
                ++i;
            }
        }
        paint(at_, i, styles_.comment);
    }

    /** @brief `#include <file>`, or the name of another directive. */
    void directive() {
        std::size_t end = at_ + 1;
        while (end < line_.size() && is_space(line_[end])) {
            ++end;
        }
        const std::size_t name = end;
        while (end < line_.size() && is_word(line_[end])) {
            ++end;
        }
        const bool include = line_.substr(name, end - name) == "include";
        paint(at_, end, styles_.keyword);
        if (include) {
            while (at_ < line_.size() && is_space(line_[at_])) {
                ++at_;
            }
            if (const std::size_t close = line_.find('>', at_); peek(at_) == '<' && close != std::string_view::npos) {
                paint(at_, close + 1, styles_.string);
            }
        }
    }

    // --- strings --------------------------------------------------------------------------------

    /** @brief The rest of a string, whose end is in `open_`, from `skip` characters after the current one. */
    void finish_string(std::size_t skip) {
        for (std::size_t i = at_ + skip; i < line_.size(); ++i) {
            if (open_.escapes && line_[i] == '\\') {
                ++i;
            } else if (line_.substr(i).starts_with(open_.closing)) {
                paint_string(i + open_.closing.size());
                open_.closing.clear();
                return;
            }
        }
        // A line that ends with a backslash goes on, whatever the kind of string.
        std::size_t backslashes = 0;
        while (backslashes < line_.size() && line_[line_.size() - 1 - backslashes] == '\\') {
            ++backslashes;
        }
        if (!open_.several_lines && !(open_.escapes && backslashes % 2 == 1)) {
            open_.closing.clear();
        }
        paint_string(line_.size());
    }

    /** @brief Paints a string, or the key that it is. */
    void paint_string(std::size_t end) {
        const bool key = language_.keys != Keys::Shell && is_key_before(end);
        paint(at_, end, key ? styles_.key : styles_.string);
    }

    /** @brief A string in quotes; returns whether there is one. */
    bool quoted() {
        if (language_.block_scalars && at_ > 0 && is_word(line_[at_ - 1])) {
            return false; // the apostrophe of a text without quotes
        }
        for (const StringRule& rule : language_.strings) {
            if (!starts_with(rule.quote)) {
                continue;
            }
            if (language_.lifetimes && rule.quote == "'" && !is_character()) {
                std::size_t end = at_ + 1;
                while (end < line_.size() && is_word(line_[end])) {
                    ++end;
                }
                paint(at_, end, styles_.keyword);
                return true;
            }
            open_.closing = rule.quote;
            open_.escapes = rule.escapes;
            open_.several_lines = rule.several_lines;
            finish_string(rule.quote.size());
            return true;
        }
        return false;
    }

    /** @brief Whether the `'` begins a character, and not a lifetime. */
    [[nodiscard]] bool is_character() const noexcept {
        if (peek(at_ + 1) == '\\') {
            return true;
        }
        std::size_t end = at_ + 2;
        while (end < line_.size() && (static_cast<unsigned char>(line_[end]) & 0xC0U) == 0x80U) {
            ++end;
        }
        return peek(end) == '\'';
    }

    /** @brief A raw string; returns whether there is one. */
    bool raw_string() {
        if (language_.raw_strings == RawStrings::None || (at_ > 0 && is_word(line_[at_ - 1]))) {
            return false;
        }
        const bool cpp = language_.raw_strings == RawStrings::Cpp;
        std::size_t i = at_;
        if (cpp && starts_with("u8")) {
            i += 2;
        } else if (std::string_view(cpp ? "uUL" : "bc").find(line_[at_]) != std::string_view::npos) {
            ++i;
        }
        if (peek(i) != (cpp ? 'R' : 'r')) {
            return false;
        }
        ++i;
        std::string closing;
        if (cpp) {
            const std::size_t open = line_.find('(', i);
            if (peek(i) != '"' || open == std::string_view::npos || open - i > 17) { // a delimiter has 16 at most
                return false;
            }
            closing = ")" + std::string(line_.substr(i + 1, open - i - 1)) + '"';
            i = open + 1;
        } else {
            closing = "\"";
            for (; peek(i) == '#'; ++i) {
                closing += '#';
            }
            if (peek(i) != '"') {
                return false;
            }
            ++i;
        }
        open_.closing = std::move(closing);
        open_.escapes = false;
        open_.several_lines = true;
        finish_string(i - at_);
        return true;
    }

    // --- words and numbers ----------------------------------------------------------------------

    void number() {
        const bool dates = language_.keys == Keys::Toml || language_.block_scalars;
        std::size_t end = at_ + 1;
        for (; end < line_.size(); ++end) {
            const char c = line_[end];
            const char before = line_[end - 1];
            const bool exponent = (c == '+' || c == '-') && (before == 'e' || before == 'E') && !is_hexadecimal();
            const bool date = dates && (c == '-' || c == ':') && is_digit(before) && is_digit(peek(end + 1));
            // Not the first dot of `1..2`, nor that of Rust's `1.max(2)`.
            const char after = peek(end + 1);
            const bool decimal = c == '.' && after != '.' && !(language_.lifetimes && is_word(after) && !is_digit(after));
            const bool separator = c == '\'' && language_.quotes_in_numbers && is_word(after);
            if (!is_word(c) && !exponent && !date && !decimal && !separator) {
                break;
            }
        }
        paint(at_, end, is_key_before(end) ? styles_.key : styles_.number);
    }

    [[nodiscard]] bool is_hexadecimal() const noexcept {
        return line_[at_] == '0' && (peek(at_ + 1) == 'x' || peek(at_ + 1) == 'X');
    }

    void word() {
        std::size_t end = at_ + 1;
        while (end < line_.size() && (is_word(line_[end]) || (language_.dashes_in_words && line_[end] == '-'))) {
            ++end;
        }
        const std::string_view word = line_.substr(at_, end - at_);
        const bool keyword = std::ranges::binary_search(language_.keywords, word);
        const char quote = peek(end);
        // A prefix such as f"..." or L"..." belongs to the string.
        if ((quote == '"' || quote == '\'') && word.size() <= 2 && !keyword && language_.keys == Keys::None) {
            paint(at_, end, styles_.string);
            quoted();
            return;
        }
        if (is_key_before(end)) {
            paint(at_, end, styles_.key);
        } else if (keyword && (!language_.block_scalars || is_whole_value(end))) {
            paint(at_, end, styles_.keyword);
        } else {
            at_ = end;
        }
    }

    /** @brief Whether the word up to `end` is a value of its own in YAML, and not part of a text without quotes. */
    [[nodiscard]] bool is_whole_value(std::size_t end) const noexcept {
        const std::size_t before = at_ == 0 ? std::string_view::npos : line_.find_last_not_of(" \t", at_ - 1);
        const std::size_t after = line_.find_first_not_of(" \t\r", end);
        return (before == std::string_view::npos || std::string_view(":-,[{").find(line_[before]) != std::string_view::npos) &&
               (after == std::string_view::npos || std::string_view(",]}#").find(line_[after]) != std::string_view::npos);
    }

    /** @brief Whether what ends at `end` is a key. */
    [[nodiscard]] bool is_key_before(std::size_t end) const noexcept {
        std::size_t next = end;
        if (language_.keys != Keys::Shell) {
            while (next < line_.size() && is_space(line_[next])) {
                ++next;
            }
        }
        switch (language_.keys) {
        case Keys::None:
            break;
        case Keys::Toml:
            // The parts of a dotted key, but not those of a number.
            return peek(next) == '=' || (peek(next) == '.' && line_.find('=', next) != std::string_view::npos && !in_value_);
        case Keys::Colon:
            return peek(next) == ':' && (!language_.block_scalars || next + 1 == line_.size() || is_space(line_[next + 1]));
        case Keys::Shell:
            return peek(next) == '=' && (at_ == 0 || is_space(line_[at_ - 1]));
        }
        return false;
    }

    /** @brief `[table]` or `[[table]]`. */
    void table_name() {
        while (peek(at_) == '[') {
            paint(at_, at_ + 1, styles_.punctuation);
        }
        const std::size_t end = std::min(line_.find_first_of("]#", at_), line_.size());
        paint(at_, end, styles_.key);
    }

    /** @brief `$name`, `${name}`, or the beginning of `${name:-...}`. */
    void variable() {
        std::size_t end = at_ + 1;
        const bool braces = peek(end) == '{';
        if (braces) {
            ++end;
        }
        const std::size_t name = end;
        while (end < line_.size() && is_word(line_[end])) {
            ++end;
        }
        if (end == name && std::string_view("?!#@*$-").find(peek(end)) != std::string_view::npos && end < line_.size()) {
            ++end;
        }
        if (braces && peek(end) == '}') {
            ++end;
        }
        paint(at_, end, styles_.key);
    }

    // --- YAML -----------------------------------------------------------------------------------

    [[nodiscard]] std::size_t indentation() const noexcept { return std::min(line_.find_first_not_of(' '), line_.size()); }

    /** @brief Whether the `|` or `>` is the last thing on the line, before its options and a comment. */
    [[nodiscard]] bool is_scalar_header() const noexcept {
        std::size_t end = at_ + 1;
        while (end < line_.size() && (is_digit(line_[end]) || line_[end] == '+' || line_[end] == '-')) {
            ++end;
        }
        while (end < line_.size() && is_space(line_[end])) {
            ++end;
        }
        return end == line_.size() || line_[end] == '#';
    }

    /** @brief A line of a text block; returns whether the line is one. */
    bool continue_scalar() {
        if (!open_.scalar.has_value()) {
            return false;
        }
        const std::size_t indent = indentation();
        if (indent < line_.size() && indent <= *open_.scalar) {
            open_.scalar.reset();
            return false;
        }
        paint(indent, line_.size(), styles_.string);
        return true;
    }

    const Language& language_;
    const SyntaxStyles& styles_;
    Open& open_;
    std::string_view line_;
    std::size_t at_ = 0;
    bool line_start_ = true; ///< Whether there were only spaces so far.
    bool in_value_ = false;  ///< Whether there was a `=`, in TOML.
    std::vector<StyledSpan> spans_;
};

/** @brief The state of a `SyntaxHighlighter`. */
class SyntaxState final : public HighlighterState {
public:
    SyntaxState(const Language& language, const SyntaxStyles& styles, std::string_view snippet)
        : language_(language), styles_(styles) {
        if (starts_in_comment(snippet)) {
            open_.comments = 1;
        }
    }

    [[nodiscard]] std::vector<StyledSpan> highlight_line(std::string_view line) override {
        return Lexer(language_, styles_, open_, line).run();
    }

private:
    /** @brief Whether the first comment end in the snippet has no beginning. */
    [[nodiscard]] bool starts_in_comment(std::string_view snippet) const {
        const std::size_t end = snippet.find("*/");
        if (!language_.block_comments || end == std::string_view::npos || snippet.find("/*") < end) {
            return false;
        }
        // Not the one in a string such as "**/*.cpp".
        const std::string_view before = snippet.substr(snippet.substr(0, end).rfind('\n') + 1);
        const std::string_view line = before.substr(0, before.find('\n'));
        const std::size_t column = static_cast<std::size_t>(snippet.data() + end - line.data());
        return std::ranges::count(line.substr(0, column), '"') % 2 == 0 ||
               line.find('"', column) == std::string_view::npos;
    }

    const Language& language_;
    const SyntaxStyles& styles_;
    Open open_;
};

/** @brief The language of a snippet, found like miette's own highlighter does it; or null. */
const Language* detect(const SpanContents& source) {
    if (const std::optional<std::string_view> language = source.language()) {
        return highlight::language_named(*language);
    }
    if (const std::optional<std::string_view> name = source.name()) {
        bool extension = false;
        const Language* language = highlight::language_of_file(*name, extension);
        if (extension) {
            return language;
        }
    }
    const std::string_view data = source.data();
    return source.line() == 0 ? highlight::language_of_script(data.substr(0, data.find('\n'))) : nullptr;
}

} // namespace

// --- SyntaxStyles -------------------------------------------------------------------------------

SyntaxStyles SyntaxStyles::ansi() {
    return {
        .keyword = {.foreground = AnsiColor::Magenta},
        .string = {.foreground = AnsiColor::Green},
        .number = {.foreground = AnsiColor::Yellow},
        .comment = {.foreground = AnsiColor::BrightBlack},
        .key = {.foreground = AnsiColor::Blue},
        .punctuation = {},
    };
}

SyntaxStyles SyntaxStyles::rgb() {
    return {
        .keyword = {.foreground = Color::rgb(198, 146, 233)},
        .string = {.foreground = Color::rgb(158, 206, 106)},
        .number = {.foreground = Color::rgb(255, 170, 102)},
        .comment = {.foreground = Color::rgb(128, 138, 160)},
        .key = {.foreground = Color::rgb(122, 172, 247)},
        .punctuation = {.foreground = Color::rgb(160, 175, 205)},
    };
}

// --- SyntaxHighlighter --------------------------------------------------------------------------

SyntaxHighlighter::SyntaxHighlighter() : SyntaxHighlighter(SyntaxStyles::ansi()) {}
SyntaxHighlighter::SyntaxHighlighter(SyntaxStyles styles) : styles_(std::move(styles)) {}

std::unique_ptr<HighlighterState> SyntaxHighlighter::start_highlighter_state(const SpanContents& source) const {
    const Language* language = detect(source);
    return language != nullptr ? std::make_unique<SyntaxState>(*language, styles_, source.data()) : nullptr;
}

} // namespace miette
