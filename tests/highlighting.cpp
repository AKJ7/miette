// Syntax highlighting: what the graphical handler does with a highlighter, and the built-in one's languages.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

#include "../src/render/handler.hpp"

using miette::AnsiColor;
using miette::GraphicalReportHandler;
using miette::GraphicalTheme;
using miette::SourceSpan;
using miette::Style;
using miette::StyledSpan;
using miette::SyntaxHighlighter;
using miette::SyntaxStyles;

namespace {

// --- the interface ------------------------------------------------------------------------------

/** @brief Returns the same spans for every line. */
class Fixed final : public miette::Highlighter {
public:
    explicit Fixed(std::vector<StyledSpan> spans) : spans_(std::move(spans)) {}

    [[nodiscard]] std::unique_ptr<miette::HighlighterState>
    start_highlighter_state(const miette::SpanContents& /*source*/) const override {
        class State final : public miette::HighlighterState {
        public:
            explicit State(const std::vector<StyledSpan>& spans) : spans_(spans) {}
            [[nodiscard]] std::vector<StyledSpan> highlight_line(std::string_view /*line*/) override { return spans_; }

        private:
            const std::vector<StyledSpan>& spans_;
        };
        return std::make_unique<State>(spans_);
    }

private:
    std::vector<StyledSpan> spans_;
};

const Style red{.foreground = AnsiColor::Red};
const Style green_italic{.foreground = AnsiColor::Green, .italic = true};
const Style red_bold{.foreground = AnsiColor::Red, .bold = true};

/** @brief The first line of the source in a report, after its number. */
std::string first_line(GraphicalReportHandler handler, const std::string& source) {
    std::string out;
    handler.render_report(out, miette::MietteDiagnostic("m")
                                   .with_label(miette::LabeledSpan::underline({0, 1}))
                                   .with_source_code(source));
    const std::size_t start = out.find("1 │ ") + std::string_view("1 │ ").size();
    return out.substr(start, out.find('\n', start) - start);
}

std::string painted(std::vector<StyledSpan> spans, const std::string& source) {
    return first_line(GraphicalReportHandler(GraphicalTheme::unicode_nocolor()).with_syntax_highlighting(Fixed(std::move(spans))),
                      source);
}

// The expected codes are those of owo-colors' StyledList, from its own tests.
TEST(Highlighter, WritesTheCodesOfAStyledList) {
    EXPECT_EQ(painted({{{0, 3}, red}, {{3, 12}, green_italic}, {{15, 8}, red_bold}}, "redgreen italicred bold"),
              "\x1b[31mred\x1b[32;3mgreen italic\x1b[0m\x1b[31;1mred bold\x1b[0m");
    EXPECT_EQ(painted({{{0, 3}, red}, {{3, 12}, green_italic}}, "redgreen italicplain"),
              "\x1b[31mred\x1b[32;3mgreen italic\x1b[0mplain");
}

TEST(Highlighter, SpansCanBeAnything) {
    EXPECT_EQ(painted({}, "abc"), "abc");
    EXPECT_EQ(painted({{{1, 1}, red}}, "abc"), "a\x1b[31mb\x1b[0mc");
    EXPECT_EQ(painted({{{2, 100}, red}}, "abc"), "ab\x1b[31mc\x1b[0m");
    EXPECT_EQ(painted({{{100, 1}, red}, {{static_cast<std::size_t>(-1), 5}, red}}, "abc"), "abc");
    EXPECT_EQ(painted({{{0, 2}, red}, {{1, 2}, green_italic}}, "abc"), "\x1b[31mab\x1b[32;3mc\x1b[0m");
    EXPECT_EQ(painted({{{0, 0}, red}, {{1, 1}, Style()}}, "abc"), "abc");
    EXPECT_EQ(painted({{{0, 1}, red}, {{1, 1}, red}}, "abc"), "\x1b[31mab\x1b[0mc");
    EXPECT_EQ(painted({{{0, 3}, red}}, "\ta\tb"), "\x1b[31m    a   \x1b[0mb"); // tabs are still tab stops
    EXPECT_EQ(painted({{{1, 1}, red}}, "éa"), "éa");                          // a part of a character
}

TEST(Highlighter, OnlyTheSourceIsPainted) {
    const auto handler = [] { return GraphicalReportHandler(GraphicalTheme::unicode_nocolor()); };
    const auto d = miette::MietteDiagnostic("m")
                       .with_label(miette::LabeledSpan::at({4, 1}, "here"))
                       .with_source_code(miette::NamedSource("a.cpp", "int x = 1; // y\n"));
    std::string plain;
    handler().render_report(plain, d);
    std::string highlighted;
    handler().with_syntax_highlighting(SyntaxHighlighter()).render_report(highlighted, d);
    const std::string line = "int x = 1; // y";
    const std::string painted_line = "\x1b[35mint\x1b[0m x = \x1b[33m1\x1b[0m; \x1b[90m// y\x1b[0m";
    std::string expected = plain;
    expected.replace(expected.find(line), line.size(), painted_line);
    EXPECT_EQ(highlighted, expected);

    std::string without;
    handler().with_syntax_highlighting(SyntaxHighlighter()).without_syntax_highlighting().render_report(without, d);
    EXPECT_EQ(without, plain);
    std::string blank;
    handler().with_syntax_highlighting(miette::BlankHighlighter()).render_report(blank, d);
    EXPECT_EQ(blank, plain);
}

/** @brief Whether a handler built for a terminal, or for a file, highlights: miette's `test_highlighter_option`. */
bool highlights(miette::MietteHandlerOpts options, bool color_terminal) {
    const auto environment = [&](const char* name) {
        return color_terminal && std::string_view(name) == "TERM" ? std::optional<std::string>("xterm") : std::nullopt;
    };
    const auto handler = miette::detail::HandlerBuilder::build(std::move(options), environment,
                                                               {.is_terminal = color_terminal}, 80);
    std::string out;
    handler.debug(miette::MietteDiagnostic("m")
                      .with_label(miette::LabeledSpan::underline({0, 1}))
                      .with_source_code(miette::NamedSource("a.json", "true")),
                  out);
    return out.find("\x1b[35mtrue") != std::string::npos;
}

TEST(Highlighter, NeedsColor) {
    const auto options = [] { return miette::MietteHandlerOpts().with_syntax_highlighting(SyntaxHighlighter()); };
    EXPECT_FALSE(highlights(options().color(false), true));
    EXPECT_FALSE(highlights(options(), false));
    EXPECT_TRUE(highlights(options(), true));
    EXPECT_TRUE(highlights(options().color(true), false));
    EXPECT_TRUE(highlights(options().rgb_colors(miette::RgbColors::Never), true));
    EXPECT_FALSE(highlights(miette::MietteHandlerOpts(), true)); // only on request
    EXPECT_FALSE(highlights(options().without_syntax_highlighting(), true));
    EXPECT_FALSE(highlights(options().force_narrated(true), true));
}

// --- the languages ------------------------------------------------------------------------------

/** @brief Styles whose names are in the tags below. */
SyntaxStyles tagged_styles() {
    return {.keyword = {.foreground = miette::Color::xterm(1)}, .string = {.foreground = miette::Color::xterm(2)},
            .number = {.foreground = miette::Color::xterm(3)},  .comment = {.foreground = miette::Color::xterm(4)},
            .key = {.foreground = miette::Color::xterm(5)},     .punctuation = {}};
}

/** @brief The source with its parts in brackets: `[k:int]`, with s, n, c and y (key) for the others. */
std::string tagged(const std::string& name, const std::string& source, std::optional<std::string> language = {}) {
    miette::NamedSource named(name, source);
    if (language.has_value()) {
        named = std::move(named).with_language(*std::move(language));
    }
    const auto contents = named.read_span({0, source.size()}, 0, 0);
    const SyntaxHighlighter highlighter(tagged_styles());
    const auto state = highlighter.start_highlighter_state(**contents);
    if (state == nullptr) {
        return "unknown";
    }
    const SyntaxStyles styles = tagged_styles();
    std::string result;
    for (std::string_view rest = source; !rest.empty();) {
        const std::string_view line = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(std::min(line.size() + 1, rest.size()));
        std::size_t at = 0;
        for (const auto& [span, style] : state->highlight_line(line)) {
            const char tag = style == styles.keyword   ? 'k'
                             : style == styles.string  ? 's'
                             : style == styles.number  ? 'n'
                             : style == styles.comment ? 'c'
                                                       : 'y';
            result += line.substr(at, span.offset() - at);
            result.append("[") += tag;
            result.append(":").append(line.substr(span.offset(), span.len())) += ']';
            at = span.offset() + span.len();
        }
        result.append(line.substr(at)) += '\n';
    }
    result.pop_back();
    return result;
}

TEST(Languages, C) {
    EXPECT_EQ(tagged("a.c", "#include <stdio.h> // io\n  # define N 0x1F\nstatic char c = '\\'';"),
              "[k:#include] [s:<stdio.h>] [c:// io]\n  [k:# define] N [n:0x1F]\n[k:static] [k:char] c = [s:'\\''];");
    EXPECT_EQ(tagged("a.c", "s = \"a\\\nb\"; class"), "s = [s:\"a\\]\n[s:b\"]; class"); // no keyword in C
    EXPECT_EQ(tagged("a.c", "s = \"a\nint b"), "s = [s:\"a]\n[k:int] b");             // not closed
}

TEST(Languages, Cpp) {
    EXPECT_EQ(tagged("a.hpp", "auto s = u8R\"x(a)\" \n)x\" + L\"b\";"),
              "[k:auto] s = [s:u8R\"x(a)\" ]\n[s:)x\"] + [s:L\"b\"];");
    EXPECT_EQ(tagged("a.cpp", "x = 1'000.5e-3f + 0xE+1 /* a\n /* b */ int"),
              "x = [n:1'000.5e-3f] + [n:0xE]+[n:1] [c:/* a]\n[c: /* b */] [k:int]");
    EXPECT_EQ(tagged("a.cpp", "integer int_ _int"), "integer int_ _int");
}

TEST(Languages, Rust) {
    EXPECT_EQ(tagged("a.rs", "fn f<'a>(x: &'a str) { 'x'; '\\n'; 'é' }"),
              "[k:fn] f<[k:'a]>(x: &[k:'a] [k:str]) { [s:'x']; [s:'\\n']; [s:'é'] }");
    EXPECT_EQ(tagged("a.rs", "let s = br#\"a\"b\"#; 1..2; 1.5; 1.max(2) /* /* */ x\n */ r#fn"),
              "[k:let] s = [s:br#\"a\"b\"#]; [n:1]..[n:2]; [n:1.5]; [n:1].max([n:2]) [c:/* /* */ x]\n[c: */] r#[k:fn]");
    EXPECT_EQ(tagged("a.rs", "\"a\nfn\" fn"), "[s:\"a]\n[s:fn\"] [k:fn]");
}

TEST(Languages, Python) {
    EXPECT_EQ(tagged("a.py", "def f(): # x\n  '''doc\n  def\n  ''' ; return rb'\\'' + f\"{x}\""),
              "[k:def] f(): [c:# x]\n  [s:'''doc]\n[s:  def]\n[s:  '''] ; [k:return] [s:rb'\\''] + [s:f\"{x}\"]");
}

TEST(Languages, Shell) {
    EXPECT_EQ(tagged("a.sh", "if [ \"$a\" ]; then x=1 # c\n  echo ${b}#no $# don\\'t 'a\nb'"),
              "[k:if] [ [s:\"$a\"] ]; [k:then] [y:x]=[n:1] [c:# c]\n  echo [y:${b}]#no [y:$#] don\\'t [s:'a]\n[s:b']");
    EXPECT_EQ(tagged("run", "#!/usr/bin/env -S bash -e\nfi"), "[c:#!/usr/bin/env -S bash -e]\n[k:fi]");
}

TEST(Languages, Toml) {
    EXPECT_EQ(tagged("cx.toml", "[a.b] # t\nx-y.z = 1.0\n\"k\" = { v = true }\nd = 1979-05-27T07:32:00Z\ns = '\\'"),
              "[[y:a.b]] [c:# t]\n[y:x-y].[y:z] = [n:1.0]\n[y:\"k\"] = { [y:v] = [k:true] }\n[y:d] = [n:1979-05-27T07:32:00Z]\n"
              "[y:s] = [s:'\\']");
    EXPECT_EQ(tagged("cx.toml", "s = \"\"\"a\nb = 1\n\"\"\"\nc = 2"), "[y:s] = [s:\"\"\"a]\n[s:b = 1]\n[s:\"\"\"]\n[y:c] = [n:2]");
}

TEST(Languages, Yaml) {
    EXPECT_EQ(tagged("a.yml", "on: push # c\nrun: |\n  a: 1\n\n  b\nx: true"),
              "[y:on]: push [c:# c]\n[y:run]: |\n  [s:a: 1]\n\n  [s:b]\n[y:x]: [k:true]");
    EXPECT_EQ(tagged("a.yaml", "a: it's on http://x#y\n- 'q''r'\n- [yes, 2]"),
              "[y:a]: it's on http://x#y\n- [s:'q''r']\n- [[k:yes], [n:2]]");
}

TEST(Languages, Json) {
    EXPECT_EQ(tagged("a.json", "{\"a\\\"\": [\"b\", -1.5e+3, null]} // c"),
              "{[y:\"a\\\"\"]: [[s:\"b\"], -[n:1.5e+3], [k:null]]} [c:// c]");
}

TEST(Languages, AreFoundLikeInMiette) {
    EXPECT_EQ(tagged("a.txt", "int", "C++"), "[k:int]");         // the language counts more than the name
    EXPECT_EQ(tagged("a.cpp", "int", "Klingon"), "unknown");
    EXPECT_EQ(tagged("dir.cpp/file", "int"), "unknown");
    EXPECT_EQ(tagged("C:\\x\\A.CPP", "int"), "[k:int]");
    EXPECT_EQ(tagged(".sh", "if"), "unknown");
    EXPECT_EQ(tagged("a.txt", "#!/bin/sh"), "unknown");
    EXPECT_EQ(tagged("a", "#!/usr/bin/python3.12\nif"), "[c:#!/usr/bin/python3.12]\n[k:if]");
    EXPECT_EQ(tagged("a", "#!"), "unknown");
}

TEST(Languages, SnippetsCanStartInAComment) {
    EXPECT_EQ(tagged("a.c", "don't if */ if"), "[c:don't if */] [k:if]");
    EXPECT_EQ(tagged("a.c", "if\n\"if */ if"), "[c:if]\n[c:\"if */] [k:if]");
    EXPECT_EQ(tagged("a.c", "if /* */"), "[k:if] [c:/* */]");
    EXPECT_EQ(tagged("a.json", "[\"**/*.cpp\", true]"), "[[s:\"**/*.cpp\"], [k:true]]");
}

TEST(Languages, TakeAnyBytes) {
    std::mt19937 random(20261227); // NOLINT(cert-msc51-cpp): the same cases every time
    const auto below = [&](std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(random); };
    const std::vector<std::string> pieces{"a", "\"", "'", "\\", "/*", "*/", "//", "#", "$", "{", "R\"(", ")\"", "r#\"", "1",
                                          ".", "=",  ":", "|",  "\n", " ",  "-",  "[", "]", "\xFF", "é", "\t", "\r"};
    for (const char* language : {"c", "c++", "rust", "python", "shell", "toml", "yaml", "json"}) {
        for (int i = 0; i < 500; ++i) {
            std::string source;
            for (std::size_t n = below(30); n > 0; --n) {
                source += pieces[below(pieces.size())];
            }
            const auto contents = miette::MietteSpanContents(source, {0, source.size()}, 0, 0, 0).with_language(language);
            const SyntaxHighlighter highlighter(SyntaxStyles::rgb());
            const auto lines = highlighter.start_highlighter_state(contents);
            for (std::string_view rest = source; !rest.empty();) {
                const std::string_view line = rest.substr(0, rest.find('\n'));
                rest.remove_prefix(std::min(line.size() + 1, rest.size()));
                std::size_t at = 0;
                for (const StyledSpan& span : lines->highlight_line(line)) {
                    ASSERT_GE(span.span.offset(), at);
                    ASSERT_GT(span.span.len(), 0U);
                    at = span.span.offset() + span.span.len();
                    ASSERT_LE(at, line.size());
                }
            }
        }
    }
}

} // namespace
