/**
 * @file theme.hpp
 * @brief How reports look: `Style` and `Color`, and `GraphicalTheme`, which has the characters
 * reports are drawn with and the styles they are painted in.
 *
 * @code
 * miette::GraphicalTheme theme = miette::GraphicalTheme::unicode();
 * theme.styles.error = {.foreground = miette::Color::rgb(255, 85, 85), .bold = true};
 * theme.characters.error = "✗";
 * @endcode
 */
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <miette/export.hpp>

#include "detail/config.hpp"

namespace miette {

// --- colors -------------------------------------------------------------------------------------

/** @brief The 16 colors every color terminal has. What they look like is up to the terminal's theme. */
enum class AnsiColor : std::uint8_t {
    Black,
    Red,
    Green,
    Yellow,
    Blue,
    Magenta,
    Cyan,
    White,
    BrightBlack,
    BrightRed,
    BrightGreen,
    BrightYellow,
    BrightBlue,
    BrightMagenta,
    BrightCyan,
    BrightWhite,
};

/** @brief How many colors a terminal has. */
enum class ColorLevel : std::uint8_t {
    None,      ///< No color, and no escape codes at all.
    Basic,     ///< The 16 colors of `AnsiColor`.
    Ansi256,   ///< The 256 colors of xterm.
    TrueColor, ///< 24-bit colors.
};

/** @brief A color: one of the terminal's 16, one of xterm's 256, or a 24-bit one. */
class MIETTE_EXPORT Color {
public:
    /** @param color one of the terminal's 16 colors. */
    constexpr Color(AnsiColor color) noexcept // NOLINT(google-explicit-constructor)
        : kind_(ColorLevel::Basic), red_(static_cast<std::uint8_t>(color)) {}

    /**
     * @brief One of xterm's 256 colors.
     *
     * @param index 0 to 15 are the terminal's 16 colors, 16 to 231 a 6x6x6 cube, 232 to 255 grays.
     */
    [[nodiscard]] static constexpr Color xterm(std::uint8_t index) noexcept {
        return {ColorLevel::Ansi256, index, 0, 0};
    }

    /** @brief A 24-bit color. */
    [[nodiscard]] static constexpr Color rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept {
        return {ColorLevel::TrueColor, red, green, blue};
    }

    /**
     * @brief The closest color a terminal can show.
     *
     * @param level how many colors the terminal has. `ColorLevel::None` gives the same as `Basic`: leaving
     * colors out is up to the `Style`.
     * @return this color if the terminal has it, or else the nearest one.
     */
    [[nodiscard]] Color downgraded(ColorLevel level) const noexcept;

    /** @brief Whether both are the same color of the same palette. */
    friend constexpr bool operator==(const Color&, const Color&) noexcept = default;

private:
    friend struct Style;

    constexpr Color(ColorLevel kind, std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept
        : kind_(kind), red_(red), green_(green), blue_(blue) {}

    ColorLevel kind_;         ///< The first level that has the color.
    std::uint8_t red_;        ///< The red part, or the number of a color that isn't 24-bit.
    std::uint8_t green_ = 0;  ///< The green part.
    std::uint8_t blue_ = 0;   ///< The blue part.
};

// --- styles -------------------------------------------------------------------------------------

/**
 * @brief How to paint a text: `owo_colors::Style`.
 *
 * @code
 * const miette::Style link{.foreground = miette::AnsiColor::Cyan, .bold = true, .underline = true};
 * std::cout << link.apply("https://docs.rs/miette");
 * @endcode
 */
struct MIETTE_EXPORT Style {
    std::optional<Color> foreground{}; ///< The text's color; the terminal's by default.
    std::optional<Color> background{}; ///< The color behind it; the terminal's by default.
    bool bold = false;
    bool dimmed = false;
    bool italic = false;
    bool underline = false;
    bool blink = false;
    bool blink_fast = false;
    bool reversed = false; ///< Swaps the two colors.
    bool hidden = false;
    bool strikethrough = false;

    /** @brief Whether the style changes nothing. */
    [[nodiscard]] bool is_plain() const noexcept { return *this == Style(); }

    /** @brief The escape code that turns the style on; empty for a plain style. */
    [[nodiscard]] std::string prefix() const;
    /** @brief The escape code that turns every style off; empty for a plain style. */
    [[nodiscard]] std::string_view suffix() const noexcept;
    /**
     * @brief Paints a text.
     *
     * @param text the text.
     * @return the text between `prefix()` and `suffix()`.
     */
    [[nodiscard]] std::string apply(std::string_view text) const;

    /**
     * @brief The closest style a terminal can show.
     *
     * @param level how many colors the terminal has.
     * @return the style with the nearest colors, or a plain style for `ColorLevel::None`.
     */
    [[nodiscard]] Style downgraded(ColorLevel level) const noexcept;

    /** @brief Whether both are the same in every way. */
    friend bool operator==(const Style&, const Style&) noexcept = default;
};

// --- themes -------------------------------------------------------------------------------------

/**
 * @brief The characters reports are drawn with. Each is a UTF-8 string that takes one column, except the
 * last three, which can be any text.
 *
 * Start from a ready-made set and change what you need: one made from nothing is empty.
 */
struct MIETTE_EXPORT ThemeCharacters {
    std::string hbar{};       ///< A horizontal line.
    std::string vbar{};       ///< The line between the line numbers and the source.
    std::string xbar{};       ///< Two lines that cross.
    std::string vbar_break{}; ///< `vbar` where there is no source line.
    std::string uarrow{};     ///< An arrow up.
    std::string rarrow{};     ///< An arrow to the right, to a line of a label with several.
    std::string ltop{};       ///< A top left corner.
    std::string mtop{};       ///< A horizontal line with one that goes down.
    std::string rtop{};       ///< A top right corner.
    std::string lbot{};       ///< A bottom left corner.
    std::string rbot{};       ///< A bottom right corner.
    std::string mbot{};       ///< A horizontal line with one that goes up.
    std::string lbox{};       ///< Before the name of a source.
    std::string rbox{};       ///< After it.
    std::string lcross{};     ///< A vertical line with one that goes right.
    std::string rcross{};     ///< A vertical line with one that goes left.
    std::string underbar{};   ///< Where the line to a label's text leaves its underline.
    std::string underline{};  ///< Under the labelled source.
    std::string error{};      ///< Before the message of an error.
    std::string warning{};    ///< Before the message of a warning.
    std::string advice{};     ///< Before the message of an advice.

    /** @brief Box drawing characters. */
    [[nodiscard]] static ThemeCharacters unicode();
    /** @brief Box drawing characters, with an emoji before the message. */
    [[nodiscard]] static ThemeCharacters emoji();
    /** @brief ASCII only. */
    [[nodiscard]] static ThemeCharacters ascii();

    /** @brief Whether every character is the same. */
    friend bool operator==(const ThemeCharacters&, const ThemeCharacters&) = default;
};

/** @brief The styles reports are painted in. */
struct MIETTE_EXPORT ThemeStyles {
    Style error{};                    ///< Errors, and their causes.
    Style warning{};                  ///< Warnings.
    Style advice{};                   ///< Advice.
    Style help{};                     ///< The help text.
    Style link{};                     ///< File names, links and URLs.
    Style linum{};                    ///< Line numbers.
    std::vector<Style> highlights{};  ///< The labels, in turn.

    /** @brief 24-bit colors. They can be hard to read on some backgrounds, so no theme has them by default. */
    [[nodiscard]] static ThemeStyles rgb();
    /** @brief The terminal's 16 colors. */
    [[nodiscard]] static ThemeStyles ansi();
    /** @brief No styles. */
    [[nodiscard]] static ThemeStyles none();

    /** @brief Whether every style is the same. */
    friend bool operator==(const ThemeStyles&, const ThemeStyles&) = default;
};

/** @brief How graphical reports look. */
struct MIETTE_EXPORT GraphicalTheme {
    ThemeCharacters characters; ///< What they are drawn with.
    ThemeStyles styles;         ///< What they are painted in.

    /** @brief ASCII characters and the terminal's 16 colors. */
    [[nodiscard]] static GraphicalTheme ascii();
    /** @brief Box drawing characters and the terminal's 16 colors. */
    [[nodiscard]] static GraphicalTheme unicode();
    /** @brief Box drawing characters without color. */
    [[nodiscard]] static GraphicalTheme unicode_nocolor();
    /** @brief ASCII characters without color. */
    [[nodiscard]] static GraphicalTheme none();

    /**
     * @brief The theme for what a terminal can show.
     *
     * @param level how many colors it has.
     * @param unicode whether it shows box drawing characters.
     * @return one of the four themes above.
     */
    [[nodiscard]] static GraphicalTheme for_terminal(ColorLevel level, bool unicode);

    /**
     * @brief The default theme, as Rust's `GraphicalTheme::default()` chooses it: `none()` unless
     * standard output and standard error are terminals; else `unicode_nocolor()` if the environment
     * variable `NO_COLOR` is set and not `0`; else `unicode()`.
     */
    [[nodiscard]] static GraphicalTheme detect();

    /** @brief Whether both look the same. */
    friend bool operator==(const GraphicalTheme&, const GraphicalTheme&) = default;
};

} // namespace miette
