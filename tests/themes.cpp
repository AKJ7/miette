// Colors, the escape codes of styles, and the ready-made themes.

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include <miette/miette.hpp>

using miette::AnsiColor;
using miette::Color;
using miette::ColorLevel;
using miette::GraphicalTheme;
using miette::Style;
using miette::ThemeCharacters;
using miette::ThemeStyles;

namespace {

/** @brief The numbers of a style's escape code. */
std::string codes(const Style& style) {
    const std::string prefix = style.prefix();
    return prefix.empty() ? prefix : prefix.substr(2, prefix.size() - 3);
}

std::string codes(const Color& color) { return codes(Style{.foreground = color}); }

// --- styles -------------------------------------------------------------------------------------

TEST(Style, PlainChangesNothing) {
    EXPECT_TRUE(Style().is_plain());
    EXPECT_EQ(Style().apply("text"), "text");
}

TEST(Style, PaintsText) {
    const Style style{.foreground = AnsiColor::Red, .bold = true};
    EXPECT_FALSE(style.is_plain());
    EXPECT_EQ(style.apply("text"), "\x1b[31;1mtext\x1b[0m");
}

TEST(Style, WritesEveryPart) {
    const Style all{
        .foreground = AnsiColor::Red,
        .background = AnsiColor::Blue,
        .bold = true,
        .dimmed = true,
        .italic = true,
        .underline = true,
        .blink = true,
        .blink_fast = true,
        .reversed = true,
        .hidden = true,
        .strikethrough = true,
    };
    EXPECT_EQ(codes(all), "31;44;1;2;3;4;5;6;7;8;9");
    EXPECT_EQ(codes(Style{.foreground = AnsiColor::BrightRed, .background = AnsiColor::BrightBlue}), "91;104");
    EXPECT_EQ(codes(Color::xterm(208)), "38;5;208");
    EXPECT_EQ(codes(Style{.background = Color::rgb(1, 2, 3), .underline = true}), "48;2;1;2;3;4");
}

TEST(Style, IsDowngraded) {
    const Color orange = Color::rgb(255, 135, 0);
    EXPECT_EQ(orange.downgraded(ColorLevel::TrueColor), orange);
    EXPECT_EQ(orange.downgraded(ColorLevel::Ansi256), Color::xterm(208));
    EXPECT_EQ(Color::rgb(128, 128, 128).downgraded(ColorLevel::Ansi256), Color::xterm(244));
    EXPECT_EQ(Color::rgb(255, 30, 30).downgraded(ColorLevel::Basic), Color(AnsiColor::BrightRed));
    EXPECT_EQ(Color::rgb(10, 5, 0).downgraded(ColorLevel::Basic), Color(AnsiColor::Black));
    EXPECT_EQ(Color::xterm(9).downgraded(ColorLevel::Basic), Color(AnsiColor::BrightRed));
    EXPECT_EQ(Color::xterm(46).downgraded(ColorLevel::Basic), Color(AnsiColor::BrightGreen));
    EXPECT_EQ(Color(AnsiColor::Red).downgraded(ColorLevel::Basic), Color(AnsiColor::Red));

    const Style style{.foreground = orange, .background = Color::rgb(0, 0, 0), .bold = true};
    EXPECT_EQ(codes(style.downgraded(ColorLevel::Ansi256)), "38;5;208;48;5;16;1");
    EXPECT_TRUE(style.downgraded(ColorLevel::None).is_plain());
}

// --- the ready-made themes, compared with the escape codes and characters of miette 7.6.0 -------

std::vector<std::string> all_codes(const ThemeStyles& styles) {
    std::vector<std::string> result{codes(styles.error), codes(styles.warning), codes(styles.advice),
                                    codes(styles.help),  codes(styles.link),    codes(styles.linum)};
    for (const Style& highlight : styles.highlights) {
        result.push_back(codes(highlight));
    }
    return result;
}

std::string all_characters(const ThemeCharacters& c) {
    return c.hbar + c.vbar + c.xbar + c.vbar_break + c.uarrow + c.rarrow + c.ltop + c.mtop + c.rtop + c.lbot + c.rbot +
           c.mbot + c.lbox + c.rbox + c.lcross + c.rcross + c.underbar + c.underline + c.error + c.warning + c.advice;
}

TEST(Theme, Styles) {
    using Codes = std::vector<std::string>;
    EXPECT_EQ(all_codes(ThemeStyles::ansi()), (Codes{"31", "33", "36", "36", "36;1;4", "2", "35;1", "33;1", "32;1"}));
    EXPECT_EQ(all_codes(ThemeStyles::rgb()),
              (Codes{"38;2;255;30;30", "38;2;244;191;117", "38;2;106;159;181", "38;2;106;159;181",
                     "38;2;92;157;255;1;4", "2", "38;2;246;87;248", "38;2;30;201;212", "38;2;145;246;111"}));
    EXPECT_EQ(all_codes(ThemeStyles::none()), Codes(7));
}

TEST(Theme, Characters) {
    EXPECT_EQ(all_characters(ThemeCharacters::unicode()), "─│┼·▲▶╭┬╮╰╯┴[]├┤┬─×⚠☞");
    EXPECT_EQ(all_characters(ThemeCharacters::emoji()), "─│┼·▲▶╭┬╮╰╯┴[]├┤┬─💥⚠️💡");
    EXPECT_EQ(all_characters(ThemeCharacters::ascii()), "-|+:^>,v.`'^[]|||^x!>");
}

TEST(Theme, ForTheTerminal) {
    EXPECT_EQ(GraphicalTheme::for_terminal(ColorLevel::TrueColor, true), GraphicalTheme::unicode());
    EXPECT_EQ(GraphicalTheme::for_terminal(ColorLevel::Basic, false), GraphicalTheme::ascii());
    EXPECT_EQ(GraphicalTheme::for_terminal(ColorLevel::None, true), GraphicalTheme::unicode_nocolor());
    EXPECT_EQ(GraphicalTheme::for_terminal(ColorLevel::None, false), GraphicalTheme::none());
}

} // namespace
