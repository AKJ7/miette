/**
 * @file theme.cpp
 * @brief Colors, the escape codes of styles, and the ready-made themes, which are miette's.
 */
#include <miette/theme.hpp>

#include <array>
#include <cstddef>
#include <cstdio>
#include <limits>

#include "term/terminal.hpp"

namespace miette {
namespace {

// --- colors -------------------------------------------------------------------------------------

/** @brief The parts of a 24-bit color. */
using Rgb = std::array<int, 3>;

/** @brief What xterm shows for the 16 colors; other terminals and themes differ. */
constexpr std::array<Rgb, 16> basic_colors{{
    {0, 0, 0},
    {205, 0, 0},
    {0, 205, 0},
    {205, 205, 0},
    {0, 0, 238},
    {205, 0, 205},
    {0, 205, 205},
    {229, 229, 229},
    {127, 127, 127},
    {255, 0, 0},
    {0, 255, 0},
    {255, 255, 0},
    {92, 92, 255},
    {255, 0, 255},
    {0, 255, 255},
    {255, 255, 255},
}};

constexpr int first_cube_color = 16;
constexpr int first_gray = 232;

/** @brief What one of xterm's 256 colors looks like. */
constexpr Rgb xterm_color(int index) noexcept {
    if (index < first_cube_color) {
        return basic_colors[static_cast<std::size_t>(index)];
    }
    if (index >= first_gray) {
        const int gray = 8 + 10 * (index - first_gray);
        return {gray, gray, gray};
    }
    const auto part = [](int step) { return step == 0 ? 0 : 55 + 40 * step; };
    const int cube = index - first_cube_color;
    return {part(cube / 36), part(cube / 6 % 6), part(cube % 6)};
}

/** @brief The color in `[first, last)` that is nearest to `color`; the first of several. */
std::uint8_t nearest(const Rgb& color, int first, int last) noexcept {
    int best = first;
    int best_distance = std::numeric_limits<int>::max();
    for (int index = first; index < last; ++index) {
        const Rgb candidate = xterm_color(index);
        int distance = 0;
        for (std::size_t i = 0; i < color.size(); ++i) {
            distance += (color[i] - candidate[i]) * (color[i] - candidate[i]);
        }
        if (distance < best_distance) {
            best = index;
            best_distance = distance;
        }
    }
    return static_cast<std::uint8_t>(best);
}

} // namespace

Color Color::downgraded(ColorLevel level) const noexcept {
    if (kind_ <= level || kind_ == ColorLevel::Basic) {
        return *this;
    }
    if (kind_ == ColorLevel::Ansi256 && red_ < first_cube_color) {
        return static_cast<AnsiColor>(red_); // the same color by another name
    }
    const Rgb color = kind_ == ColorLevel::Ansi256 ? xterm_color(red_) : Rgb{red_, green_, blue_};
    if (level == ColorLevel::Ansi256) {
        // Not the first 16: what they look like isn't known.
        return xterm(nearest(color, first_cube_color, 256));
    }
    return static_cast<AnsiColor>(nearest(color, 0, first_cube_color));
}

// --- styles -------------------------------------------------------------------------------------

std::string Style::prefix() const {
    std::string codes;
    const auto add = [&codes](int code) {
        if (!codes.empty()) {
            codes += ';';
        }
        codes += std::to_string(code);
    };
    // `base` is 30 for the foreground and 40 for the background.
    const auto add_color = [&add](const Color& color, int base) {
        switch (color.kind_) {
        case ColorLevel::None:
        case ColorLevel::Basic:
            add(color.red_ < 8 ? base + color.red_ : base + 60 + color.red_ - 8);
            break;
        case ColorLevel::Ansi256:
            add(base + 8);
            add(5);
            add(color.red_);
            break;
        case ColorLevel::TrueColor:
            add(base + 8);
            add(2);
            add(color.red_);
            add(color.green_);
            add(color.blue_);
            break;
        }
    };
    if (foreground.has_value()) {
        add_color(*foreground, 30);
    }
    if (background.has_value()) {
        add_color(*background, 40);
    }
    int code = 1;
    for (const bool effect : {bold, dimmed, italic, underline, blink, blink_fast, reversed, hidden, strikethrough}) {
        if (effect) {
            add(code);
        }
        ++code;
    }
    return codes.empty() ? codes : "\x1b[" + codes + "m";
}

std::string_view Style::suffix() const noexcept { return is_plain() ? "" : "\x1b[0m"; }

std::string Style::apply(std::string_view text) const {
    std::string painted = prefix();
    painted += text;
    painted += suffix();
    return painted;
}

Style Style::downgraded(ColorLevel level) const noexcept {
    if (level == ColorLevel::None) {
        return {};
    }
    Style style = *this;
    if (style.foreground.has_value()) {
        style.foreground = style.foreground->downgraded(level);
    }
    if (style.background.has_value()) {
        style.background = style.background->downgraded(level);
    }
    return style;
}

// --- characters ---------------------------------------------------------------------------------

// Written byte for byte: MSVC only reads a source file as UTF-8 when it is told to, and a project that uses this
// library may not do that.

ThemeCharacters ThemeCharacters::unicode() {
    return {
        .hbar = "\xE2\x94\x80", // ─
        .vbar = "\xE2\x94\x82", // │
        .xbar = "\xE2\x94\xBC", // ┼
        .vbar_break = "\xC2\xB7", // ·
        .uarrow = "\xE2\x96\xB2", // ▲
        .rarrow = "\xE2\x96\xB6", // ▶
        .ltop = "\xE2\x95\xAD", // ╭
        .mtop = "\xE2\x94\xAC", // ┬
        .rtop = "\xE2\x95\xAE", // ╮
        .lbot = "\xE2\x95\xB0", // ╰
        .rbot = "\xE2\x95\xAF", // ╯
        .mbot = "\xE2\x94\xB4", // ┴
        .lbox = "[",
        .rbox = "]",
        .lcross = "\xE2\x94\x9C", // ├
        .rcross = "\xE2\x94\xA4", // ┤
        .underbar = "\xE2\x94\xAC", // ┬
        .underline = "\xE2\x94\x80", // ─
        .error = "\xC3\x97", // ×
        .warning = "\xE2\x9A\xA0", // ⚠
        .advice = "\xE2\x98\x9E", // ☞
    };
}

ThemeCharacters ThemeCharacters::emoji() {
    ThemeCharacters characters = unicode();
    characters.error = "\xF0\x9F\x92\xA5"; // 💥
    characters.warning = "\xE2\x9A\xA0\xEF\xB8\x8F"; // ⚠️
    characters.advice = "\xF0\x9F\x92\xA1"; // 💡
    return characters;
}

ThemeCharacters ThemeCharacters::ascii() {
    return {
        .hbar = "-",
        .vbar = "|",
        .xbar = "+",
        .vbar_break = ":",
        .uarrow = "^",
        .rarrow = ">",
        .ltop = ",",
        .mtop = "v",
        .rtop = ".",
        .lbot = "`",
        .rbot = "'",
        .mbot = "^",
        .lbox = "[",
        .rbox = "]",
        .lcross = "|",
        .rcross = "|",
        .underbar = "|",
        .underline = "^",
        .error = "x",
        .warning = "!",
        .advice = ">",
    };
}

// --- theme styles -------------------------------------------------------------------------------

// The colors are from http://terminal.sexy, as credited in miette.
ThemeStyles ThemeStyles::rgb() {
    return {
        .error = {.foreground = Color::rgb(255, 30, 30)},
        .warning = {.foreground = Color::rgb(244, 191, 117)},
        .advice = {.foreground = Color::rgb(106, 159, 181)},
        .help = {.foreground = Color::rgb(106, 159, 181)},
        .link = {.foreground = Color::rgb(92, 157, 255), .bold = true, .underline = true},
        .linum = {.dimmed = true},
        .highlights =
            {
                {.foreground = Color::rgb(246, 87, 248)},
                {.foreground = Color::rgb(30, 201, 212)},
                {.foreground = Color::rgb(145, 246, 111)},
            },
    };
}

ThemeStyles ThemeStyles::ansi() {
    return {
        .error = {.foreground = AnsiColor::Red},
        .warning = {.foreground = AnsiColor::Yellow},
        .advice = {.foreground = AnsiColor::Cyan},
        .help = {.foreground = AnsiColor::Cyan},
        .link = {.foreground = AnsiColor::Cyan, .bold = true, .underline = true},
        .linum = {.dimmed = true},
        .highlights =
            {
                {.foreground = AnsiColor::Magenta, .bold = true},
                {.foreground = AnsiColor::Yellow, .bold = true},
                {.foreground = AnsiColor::Green, .bold = true},
            },
    };
}

// One plain highlight: there is always a style to take for a label.
ThemeStyles ThemeStyles::none() { return {.highlights = {Style()}}; }

// --- themes -------------------------------------------------------------------------------------

GraphicalTheme GraphicalTheme::ascii() { return {ThemeCharacters::ascii(), ThemeStyles::ansi()}; }
GraphicalTheme GraphicalTheme::unicode() { return {ThemeCharacters::unicode(), ThemeStyles::ansi()}; }
GraphicalTheme GraphicalTheme::unicode_nocolor() { return {ThemeCharacters::unicode(), ThemeStyles::none()}; }
GraphicalTheme GraphicalTheme::none() { return {ThemeCharacters::ascii(), ThemeStyles::none()}; }

GraphicalTheme GraphicalTheme::for_terminal(ColorLevel level, bool unicode) {
    if (level == ColorLevel::None) {
        return unicode ? unicode_nocolor() : none();
    }
    return unicode ? GraphicalTheme::unicode() : ascii();
}

GraphicalTheme GraphicalTheme::detect() {
    if (!term::console(stdout).is_terminal || !term::console(stderr).is_terminal) {
        return none();
    }
    return term::no_color(term::system_environment) ? unicode_nocolor() : unicode();
}

} // namespace miette
