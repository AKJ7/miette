/**
 * @file languages.cpp
 * @brief The tables of the languages `SyntaxHighlighter` knows.
 */
#include "languages.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace miette::highlight {
namespace {

using namespace std::string_view_literals;

// --- C and C++ ----------------------------------------------------------------------------------

constexpr std::array c_names{"c"sv};
constexpr std::array c_extensions{"c"sv};
constexpr std::array c_keywords{
    "NULL"sv, "_Alignas"sv, "_Alignof"sv, "_Atomic"sv, "_Bool"sv, "_Generic"sv, "_Noreturn"sv, "_Static_assert"sv,
    "_Thread_local"sv, "alignas"sv, "alignof"sv, "auto"sv, "bool"sv, "break"sv, "case"sv, "char"sv, "const"sv,
    "constexpr"sv, "continue"sv, "default"sv, "do"sv, "double"sv, "else"sv, "enum"sv, "extern"sv, "false"sv,
    "float"sv, "for"sv, "goto"sv, "if"sv, "inline"sv, "int"sv, "long"sv, "nullptr"sv, "register"sv, "restrict"sv,
    "return"sv, "short"sv, "signed"sv, "sizeof"sv, "static"sv, "static_assert"sv, "struct"sv, "switch"sv,
    "thread_local"sv, "true"sv, "typedef"sv, "typeof"sv, "union"sv, "unsigned"sv, "void"sv, "volatile"sv, "while"sv,
};

constexpr std::array cpp_names{"c++"sv, "cpp"sv, "cxx"sv, "cc"sv};
constexpr std::array cpp_extensions{"cpp"sv, "cc"sv,  "cxx"sv, "hpp"sv, "hh"sv,  "hxx"sv,
                                    "h"sv,   "ipp"sv, "inl"sv, "tpp"sv, "ixx"sv, "cppm"sv};
constexpr std::array cpp_keywords{
    "alignas"sv, "alignof"sv, "and"sv, "asm"sv, "auto"sv, "bool"sv, "break"sv, "case"sv, "catch"sv, "char"sv,
    "char16_t"sv, "char32_t"sv, "char8_t"sv, "class"sv, "co_await"sv, "co_return"sv, "co_yield"sv, "concept"sv,
    "const"sv, "const_cast"sv, "consteval"sv, "constexpr"sv, "constinit"sv, "continue"sv, "decltype"sv, "default"sv,
    "delete"sv, "do"sv, "double"sv, "dynamic_cast"sv, "else"sv, "enum"sv, "explicit"sv, "export"sv, "extern"sv,
    "false"sv, "final"sv, "float"sv, "for"sv, "friend"sv, "goto"sv, "if"sv, "import"sv, "inline"sv, "int"sv, "long"sv,
    "module"sv, "mutable"sv, "namespace"sv, "new"sv, "noexcept"sv, "not"sv, "nullptr"sv, "operator"sv, "or"sv,
    "override"sv, "private"sv, "protected"sv, "public"sv, "register"sv, "reinterpret_cast"sv, "requires"sv,
    "return"sv, "short"sv, "signed"sv, "sizeof"sv, "static"sv, "static_assert"sv, "static_cast"sv, "struct"sv,
    "switch"sv, "template"sv, "this"sv, "thread_local"sv, "throw"sv, "true"sv, "try"sv, "typedef"sv, "typeid"sv,
    "typename"sv, "union"sv, "unsigned"sv, "using"sv, "virtual"sv, "void"sv, "volatile"sv, "wchar_t"sv, "while"sv,
    "xor"sv,
};

constexpr std::array c_strings{StringRule{"\""}, StringRule{"'"}};

// --- Rust ---------------------------------------------------------------------------------------

constexpr std::array rust_names{"rust"sv, "rs"sv};
constexpr std::array rust_extensions{"rs"sv};
constexpr std::array rust_keywords{
    "Self"sv, "as"sv, "async"sv, "await"sv, "bool"sv, "break"sv, "char"sv, "const"sv, "continue"sv, "crate"sv,
    "dyn"sv, "else"sv, "enum"sv, "extern"sv, "f32"sv, "f64"sv, "false"sv, "fn"sv, "for"sv, "i128"sv, "i16"sv, "i32"sv,
    "i64"sv, "i8"sv, "if"sv, "impl"sv, "in"sv, "isize"sv, "let"sv, "loop"sv, "match"sv, "mod"sv, "move"sv, "mut"sv,
    "pub"sv, "ref"sv, "return"sv, "self"sv, "static"sv, "str"sv, "struct"sv, "super"sv, "trait"sv, "true"sv, "type"sv,
    "u128"sv, "u16"sv, "u32"sv, "u64"sv, "u8"sv, "union"sv, "unsafe"sv, "use"sv, "usize"sv, "where"sv, "while"sv,
};
constexpr std::array rust_strings{StringRule{"\"", true, true}, StringRule{"'"}};

// --- Python -------------------------------------------------------------------------------------

constexpr std::array python_names{"python"sv, "py"sv, "python3"sv};
constexpr std::array python_extensions{"py"sv, "pyi"sv, "pyw"sv};
constexpr std::array python_keywords{
    "False"sv, "None"sv, "True"sv, "and"sv, "as"sv, "assert"sv, "async"sv, "await"sv, "break"sv, "case"sv, "class"sv,
    "continue"sv, "def"sv, "del"sv, "elif"sv, "else"sv, "except"sv, "finally"sv, "for"sv, "from"sv, "global"sv,
    "if"sv, "import"sv, "in"sv, "is"sv, "lambda"sv, "match"sv, "nonlocal"sv, "not"sv, "or"sv, "pass"sv, "raise"sv,
    "return"sv, "try"sv, "while"sv, "with"sv, "yield"sv,
};
constexpr std::array python_strings{StringRule{"\"\"\"", true, true}, StringRule{"'''", true, true}, StringRule{"\""},
                                    StringRule{"'"}};

// --- shells -------------------------------------------------------------------------------------

constexpr std::array shell_names{"shell"sv, "sh"sv,  "bash"sv,
                                 "zsh"sv,   "ksh"sv, "dash"sv, "shellscript"sv};
constexpr std::array shell_extensions{"sh"sv, "bash"sv, "zsh"sv, "ksh"sv};
constexpr std::array shell_keywords{
    "break"sv, "case"sv, "continue"sv, "declare"sv, "do"sv, "done"sv, "elif"sv, "else"sv, "esac"sv, "exit"sv,
    "export"sv, "fi"sv, "for"sv, "function"sv, "if"sv, "in"sv, "local"sv, "readonly"sv, "return"sv, "select"sv,
    "set"sv, "shift"sv, "source"sv, "then"sv, "trap"sv, "unset"sv, "until"sv, "while"sv,
};
constexpr std::array shell_strings{StringRule{"\"", true, true}, StringRule{"'", false, true}};

// --- data ---------------------------------------------------------------------------------------

constexpr std::array toml_names{"toml"sv};
constexpr std::array toml_extensions{"toml"sv};
constexpr std::array toml_keywords{
    "false"sv, "inf"sv, "nan"sv, "true"sv,
};
constexpr std::array toml_strings{StringRule{"\"\"\"", true, true}, StringRule{"'''", false, true}, StringRule{"\""},
                                  StringRule{"'", false}};

constexpr std::array yaml_names{"yaml"sv, "yml"sv};
constexpr std::array yaml_extensions{"yaml"sv, "yml"sv};
constexpr std::array yaml_keywords{
    "False"sv, "Null"sv, "True"sv, "false"sv, "no"sv, "null"sv, "off"sv, "on"sv, "true"sv, "yes"sv,
};
constexpr std::array yaml_strings{StringRule{"\"", true, true}, StringRule{"'", false, true}};

constexpr std::array json_names{"json"sv, "jsonc"sv, "json5"sv};
constexpr std::array json_extensions{"json"sv, "jsonc"sv, "json5"sv, "jsonl"sv};
constexpr std::array json_keywords{
    "false"sv, "null"sv, "true"sv,
};
constexpr std::array json_strings{StringRule{"\""}, StringRule{"'"}};

constexpr std::array languages{
    Language{.names = c_names,
             .extensions = c_extensions,
             .keywords = c_keywords,
             .line_comment = "//",
             .block_comments = true,
             .strings = c_strings,
             .directives = true,
             .quotes_in_numbers = true},
    Language{.names = cpp_names,
             .extensions = cpp_extensions,
             .keywords = cpp_keywords,
             .line_comment = "//",
             .block_comments = true,
             .strings = c_strings,
             .raw_strings = RawStrings::Cpp,
             .directives = true,
             .quotes_in_numbers = true},
    Language{.names = rust_names,
             .extensions = rust_extensions,
             .keywords = rust_keywords,
             .line_comment = "//",
             .block_comments = true,
             .nested_comments = true,
             .strings = rust_strings,
             .raw_strings = RawStrings::Rust,
             .lifetimes = true},
    Language{.names = python_names,
             .extensions = python_extensions,
             .keywords = python_keywords,
             .line_comment = "#",
             .strings = python_strings},
    Language{.names = shell_names,
             .extensions = shell_extensions,
             .keywords = shell_keywords,
             .line_comment = "#",
             .comment_after_space = true,
             .strings = shell_strings,
             .keys = Keys::Shell,
             .dashes_in_words = true},
    Language{.names = toml_names,
             .extensions = toml_extensions,
             .keywords = toml_keywords,
             .line_comment = "#",
             .strings = toml_strings,
             .keys = Keys::Toml,
             .dashes_in_words = true},
    Language{.names = yaml_names,
             .extensions = yaml_extensions,
             .keywords = yaml_keywords,
             .line_comment = "#",
             .comment_after_space = true,
             .strings = yaml_strings,
             .keys = Keys::Colon,
             .dashes_in_words = true,
             .block_scalars = true},
    Language{.names = json_names,
             .extensions = json_extensions,
             .keywords = json_keywords,
             .line_comment = "//",
             .block_comments = true,
             .strings = json_strings,
             .keys = Keys::Colon},
};

static_assert(std::ranges::all_of(languages, [](const Language& l) { return std::ranges::is_sorted(l.keywords); }),
              "the keywords are found by binary search");

/** @brief The text with its ASCII letters in lower case. */
std::string lower(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return result;
}

/** @brief The first language with `word` in one of its lists. */
const Language* find(std::span<const std::string_view> Language::*list, const std::string& word) {
    const auto found =
        std::ranges::find_if(languages, [&](const Language& l) { return std::ranges::count(l.*list, word) != 0; });
    return found != languages.end() ? &*found : nullptr;
}

} // namespace

const Language* language_named(std::string_view name) { return find(&Language::names, lower(name)); }

const Language* language_of_file(std::string_view file_name, bool& extension) {
    file_name.remove_prefix(file_name.find_last_of("/\\") + 1); // npos + 1 is 0
    const std::size_t dot = file_name.rfind('.');
    extension = dot != std::string_view::npos && dot != 0;
    return extension ? find(&Language::extensions, lower(file_name.substr(dot + 1))) : nullptr;
}

const Language* language_of_script(std::string_view first_line) {
    if (!first_line.starts_with("#!")) {
        return nullptr;
    }
    // `#!/bin/bash -e`, or `#!/usr/bin/env python3`
    first_line.remove_prefix(2);
    while (!first_line.empty()) {
        first_line.remove_prefix(std::min(first_line.find_first_not_of(" \t\r"), first_line.size()));
        std::string_view word = first_line.substr(0, first_line.find_first_of(" \t\r"));
        first_line.remove_prefix(word.size());
        word.remove_prefix(word.rfind('/') + 1);
        if (word != "env" && !word.starts_with('-')) {
            return language_named(word.substr(0, word.find('.'))); // python3.12
        }
    }
    return nullptr;
}

} // namespace miette::highlight
