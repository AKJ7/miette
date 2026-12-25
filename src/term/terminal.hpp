/**
 * @file terminal.hpp
 * @brief What the terminal can show: colors, Unicode, links and its width; and writing to it. Not API.
 *
 * The rules are those of the Rust crates miette asks: supports-color, supports-unicode,
 * supports-hyperlinks and terminal_size. They are functions of the environment and of what the
 * system says about the stream, so tests can try every combination.
 */
#pragma once

#include <cstddef>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <miette/theme.hpp>

namespace miette::term {

/** @brief Looks up an environment variable: its value, or nothing when it isn't set. */
using Environment = std::function<std::optional<std::string>(const char* name)>;

/** @brief What the system says about a stream. */
struct Console {
    bool is_terminal = false;  ///< Whether it is a terminal, and not a file or a pipe.
    bool is_windows = false;   ///< Whether Windows' rules apply.
    bool has_escapes = true;   ///< False for a Windows console that prints escape codes instead of obeying them.
    bool is_utf8 = false;      ///< Whether it is a Windows console with the UTF-8 code page.
};

// --- the system ---------------------------------------------------------------------------------

// In posix.cpp and windows.cpp.

/** @brief The process's environment. */
[[nodiscard]] std::optional<std::string> system_environment(const char* name);

/**
 * @brief Asks the system about a stream. On Windows, this also makes the console obey escape codes, if
 * it can.
 *
 * @param stream `stdout` or `stderr`, for example.
 */
[[nodiscard]] Console console(std::FILE* stream) noexcept;

/** @brief The columns of the first of standard output, error and input that is a terminal; 0 when none is. */
[[nodiscard]] std::size_t console_width() noexcept;

/**
 * @brief Writes a text, and makes a Windows console show it as UTF-8 whatever its code page is.
 *
 * @param stream where to write.
 * @param text UTF-8 text.
 * @return whether all of it was written.
 */
bool write(std::FILE* stream, std::string_view text);

// --- the rules ----------------------------------------------------------------------------------

/** @brief Whether `NO_COLOR` is set, and not `0`. */
[[nodiscard]] bool no_color(const Environment& environment);

/** @brief Whether the process runs in continuous integration: the crate is_ci. */
[[nodiscard]] bool is_ci(const Environment& environment);

/**
 * @brief How many colors to use: supports-color.
 *
 * `FORCE_COLOR` and `CLICOLOR_FORCE` win over everything, `NO_COLOR` included. A console that doesn't
 * obey escape codes never gets any.
 */
[[nodiscard]] ColorLevel color_level(const Environment& environment, const Console& console);

/** @brief Whether to draw with more than ASCII: supports-unicode. A file or a pipe can take it. */
[[nodiscard]] bool has_unicode(const Environment& environment, const Console& console);

/** @brief Whether to write links as escape codes: supports-hyperlinks. */
[[nodiscard]] bool has_hyperlinks(const Environment& environment, const Console& console);

/**
 * @brief The columns to fill.
 *
 * @param environment where `COLUMNS` is, for when the system doesn't know.
 * @param console_width what `console_width()` says.
 * @return the columns; 80 when neither says.
 */
[[nodiscard]] std::size_t width(const Environment& environment, std::size_t console_width);

/** @brief Converts UTF-8 to UTF-16, for the Windows console; what isn't UTF-8 becomes U+FFFD. */
[[nodiscard]] std::u16string to_utf16(std::string_view text);

} // namespace miette::term
