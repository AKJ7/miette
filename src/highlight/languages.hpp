/**
 * @file languages.hpp
 * @brief The tables of the languages `SyntaxHighlighter` knows. Not API.
 */
#pragma once

#include <span>
#include <string_view>

namespace miette::highlight {

/** @brief A kind of string: how it begins and ends. */
struct StringRule {
    std::string_view quote;   ///< What it begins and ends with.
    bool escapes = true;      ///< Whether a backslash escapes the next character.
    bool several_lines = false; ///< Whether it goes on in the next line when it isn't closed.
};

/** @brief How raw strings, with a delimiter of the author's choice, are written. */
enum class RawStrings {
    None,
    Cpp,  ///< `R"x(...)x"`
    Rust, ///< `r#"..."#`
};

/** @brief How keys, which are painted apart from other words, are recognized. */
enum class Keys {
    None,
    Toml,  ///< Before a `=`, and in a table's `[name]`.
    Colon, ///< Before a `:`, as in YAML and JSON.
    Shell, ///< `$name`, `${name}`, and before a `=`.
};

/** @brief What there is to know about a language. */
struct Language {
    std::span<const std::string_view> names;      ///< In lower case: what `SpanContents::language` can be.
    std::span<const std::string_view> extensions; ///< In lower case, without the dot.
    std::span<const std::string_view> keywords;
    std::string_view line_comment;                ///< What a comment up to the end of the line begins with, or empty.
    bool comment_after_space = false;             ///< Whether that only counts at the start of a word.
    bool block_comments = false;                  ///< Whether `/*` and `*/` enclose comments.
    bool nested_comments = false;                 ///< Whether those can be inside each other.
    std::span<const StringRule> strings;          ///< The longest quotes first.
    RawStrings raw_strings = RawStrings::None;
    Keys keys = Keys::None;
    bool lifetimes = false;       ///< Whether `'a` can be a name, as in Rust.
    bool directives = false;      ///< Whether a `#` at the start of a line begins a preprocessor directive.
    bool quotes_in_numbers = false; ///< Whether `'` separates digits.
    bool dashes_in_words = false; ///< Whether `-` can be part of a word.
    bool block_scalars = false;   ///< Whether `|` and `>` begin a text of several lines, as in YAML.
};

/**
 * @brief Finds the language with a name.
 *
 * @param name such as `C++`, in any case.
 * @return the language, or null.
 */
[[nodiscard]] const Language* language_named(std::string_view name);

/**
 * @brief Finds the language of a file.
 *
 * @param file_name the file's name or path.
 * @param extension set to whether the name has an extension, known or not.
 * @return the language, or null.
 */
[[nodiscard]] const Language* language_of_file(std::string_view file_name, bool& extension);

/** @brief Finds the language a `#!` line asks for, or null. */
[[nodiscard]] const Language* language_of_script(std::string_view first_line);

} // namespace miette::highlight
