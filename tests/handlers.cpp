// The handlers with diagnostics that miette's tests don't have: circles, sources that fail and hostile input; and the
// handler MietteHandlerOpts builds for a terminal.

#include <gtest/gtest.h>

#include <cctype>
#include <cstddef>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

#include "../src/render/handler.hpp"
#include "../src/unicode/text.hpp"

using miette::DiagnosticRef;
using miette::GraphicalReportHandler;
using miette::GraphicalTheme;
using miette::JsonReportHandler;
using miette::LabeledSpan;
using miette::MietteDiagnostic;
using miette::MietteHandlerOpts;
using miette::NarratableReportHandler;
using miette::SourceSpan;

namespace {

std::string graphical(DiagnosticRef d) {
    std::string out;
    GraphicalReportHandler(GraphicalTheme::unicode_nocolor()).with_width(80).render_report(out, d);
    return out;
}

template <class Handler>
std::string text_of(const Handler& handler, DiagnosticRef d) {
    std::string out;
    handler.debug(d, out);
    return out;
}

std::size_t count(std::string_view text, std::string_view part) {
    std::size_t result = 0;
    for (std::size_t at = text.find(part); at != std::string_view::npos; at = text.find(part, at + part.size())) {
        ++result;
    }
    return result;
}

// --- circles ------------------------------------------------------------------------------------

/** @brief A diagnostic that refers to others by pointer. */
struct Node {
    std::string name;
    const Node* cause = nullptr;
    const Node* plain_cause = nullptr;
    std::vector<const Node*> others{};

    [[nodiscard]] const std::string& message() const { return name; }
    [[nodiscard]] const Node* diagnostic_source() const { return cause; }
    [[nodiscard]] std::optional<DiagnosticRef> source() const {
        return plain_cause != nullptr ? std::optional<DiagnosticRef>(*plain_cause) : std::nullopt;
    }
    [[nodiscard]] const std::vector<const Node*>& related() const { return others; }
};

TEST(Circle, OfRelatedDiagnosticsEnds) {
    Node a{.name = "aa"};
    Node b{.name = "bb"};
    a.others = {&b, &a};
    b.others = {&a, &b};
    for (const std::string& text :
         {graphical(a), text_of(NarratableReportHandler(), a), text_of(JsonReportHandler(), a)}) {
        EXPECT_EQ(count(text, "aa"), 1U) << text;
        EXPECT_EQ(count(text, "bb"), 1U) << text;
    }
}

TEST(Circle, OfCausesShowsEachOnce) {
    for (const std::size_t before : {0U, 1U, 2U, 5U}) {
        for (const std::size_t length : {1U, 2U, 3U, 7U}) {
            std::vector<Node> nodes(before + length);
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                nodes[i].name = "<" + std::to_string(i) + ">";
                nodes[i].plain_cause = i + 1 < nodes.size() ? &nodes[i + 1] : &nodes[before];
            }
            const std::string text = text_of(NarratableReportHandler(), nodes[0]);
            for (const Node& node : nodes) {
                EXPECT_EQ(count(text, node.name), 1U) << text;
            }
            for (Node& node : nodes) {
                node.cause = std::exchange(node.plain_cause, nullptr);
            }
            EXPECT_EQ(count(graphical(nodes[0]), "<"), nodes.size());
            EXPECT_LT(text_of(miette::DebugReportHandler(), nodes[0]).size(), 10000U);
        }
    }
}

/** @brief A diagnostic that always has one more. */
struct Endless {
    int depth = 0;
    [[nodiscard]] std::string message() const { return "depth " + std::to_string(depth); }
    [[nodiscard]] std::vector<Endless> related() const { return {Endless{depth + 1}}; }
};

TEST(Circle, DepthIsLimited) {
    for (const std::string& text :
         {graphical(Endless{}), text_of(NarratableReportHandler(), Endless{}), text_of(JsonReportHandler(), Endless{})}) {
        EXPECT_EQ(count(text, "depth "), 16U);
    }
}

TEST(Causes, CanBeMany) {
    std::vector<Node> nodes(5000);
    for (std::size_t i = 0; i + 1 < nodes.size(); ++i) {
        nodes[i].name = "x";
        nodes[i].plain_cause = &nodes[i + 1];
    }
    nodes.back().name = "the last";
    EXPECT_NE(graphical(nodes[0]).find("╰─▶ the last"), std::string::npos);
}

// --- sources ------------------------------------------------------------------------------------

/** @brief Source code that can be read a number of times. */
class Flaky final : public miette::SourceCode {
public:
    explicit Flaky(int reads) : reads_(reads) {}
    [[nodiscard]] result::Result<std::unique_ptr<miette::SpanContents>, miette::MietteError>
    read_span(const SourceSpan& span, std::size_t before, std::size_t after) const override {
        if (reads_-- <= 0) {
            return result::Err(miette::MietteError::io("disk \"on\" fire"));
        }
        return text_.read_span(span, before, after);
    }

private:
    mutable int reads_;
    miette::TextSource text_{"one\ntwo\nthree\n"};
};

TEST(Source, CanFail) {
    for (int reads = 0; reads < 8; ++reads) {
        const auto d = MietteDiagnostic("oops")
                           .with_labels(std::vector{LabeledSpan::at({0, 3}, "first"), LabeledSpan::at({8, 2}, "second")})
                           .with_source_code(std::make_shared<Flaky>(reads));
        const std::string text = graphical(d);
        EXPECT_NE(text.find("oops"), std::string::npos);
        if (reads < 2) {
            const std::string label = reads == 0 ? "`first` (offset: 0, length: 3)" : "`second` (offset: 8, length: 2)";
            EXPECT_NE(text.find("[Failed to read contents for label " + label + ": IoError(\"disk \\\"on\\\" fire\")]"),
                      std::string::npos)
                << text;
        }
    }
    const auto unreadable = MietteDiagnostic("oops")
                                .with_label(LabeledSpan::at({0, 3}, "first"))
                                .with_source_code(std::make_shared<Flaky>(0));
    EXPECT_EQ(text_of(NarratableReportHandler(), unreadable),
              "oops\n    Diagnostic severity: error\n"
              "Failed to read contents for label `first` (offset: 0, length: 3): disk \"on\" fire\n");
}

// miette counts the replacement character as three bytes, and the underlines after it are too far left.
TEST(Source, UnderlinesAfterInvalidUtf8LineUp) {
    const auto d = MietteDiagnostic("oops")
                       .with_label(LabeledSpan::at({9, 3}, "here"))
                       .with_source_code(std::string("\xFF\xFF\n\xFF ab c\xFF" "def\n"));
    EXPECT_EQ(graphical(d), "  × oops\n"
                            "   ╭─[2:7]\n"
                            " 1 │ ��\n"
                            " 2 │ � ab c�def\n"
                            "   ·       ─┬─\n"
                            "   ·        ╰── here\n"
                            "   ╰────\n");
}

// --- hostile input ------------------------------------------------------------------------------

/** @brief Reads JSON and throws it away: whether a text is JSON. */
class JsonChecker {
public:
    static bool accepts(std::string_view text) {
        JsonChecker checker(text);
        return checker.value() && checker.rest_.empty();
    }

private:
    explicit JsonChecker(std::string_view text) : rest_(text) {}

    void skip_spaces() {
        while (rest_.starts_with(' ')) {
            rest_.remove_prefix(1);
        }
    }
    bool take(char c) {
        skip_spaces();
        if (!rest_.starts_with(c)) {
            return false;
        }
        rest_.remove_prefix(1);
        return true;
    }
    bool string() {
        if (!take('"')) {
            return false;
        }
        while (!rest_.empty() && rest_.front() != '"') {
            if (static_cast<unsigned char>(rest_.front()) < 0x20) {
                return false;
            }
            if (rest_.front() == '\\') {
                rest_.remove_prefix(1);
                if (rest_.empty() || std::string_view("\"\\/bfnrtu").find(rest_.front()) == std::string_view::npos) {
                    return false;
                }
            }
            rest_.remove_prefix(1);
        }
        return take('"');
    }
    bool list(char close, bool keys) {
        if (take(close)) {
            return true;
        }
        do {
            if ((keys && !(string() && take(':'))) || !value()) {
                return false;
            }
        } while (take(','));
        return take(close);
    }
    bool value() {
        if (take('{')) {
            return list('}', true);
        }
        if (take('[')) {
            return list(']', false);
        }
        skip_spaces();
        if (rest_.starts_with('"')) {
            return string();
        }
        std::size_t digits = 0;
        while (digits < rest_.size() && std::isdigit(static_cast<unsigned char>(rest_[digits])) != 0) {
            ++digits;
        }
        rest_.remove_prefix(digits);
        return digits > 0;
    }

    std::string_view rest_;
};

TEST(Json, IsAlwaysJson) {
    std::string every_byte;
    for (int c = 0; c < 256; ++c) {
        every_byte += static_cast<char>(c);
    }
    const auto d = MietteDiagnostic(every_byte)
                       .with_code(every_byte)
                       .with_help(every_byte)
                       .with_url(every_byte)
                       .with_label(LabeledSpan::at({0, 1}, every_byte))
                       .with_source_code(miette::NamedSource(every_byte, every_byte));
    const std::string text = text_of(JsonReportHandler(), d);
    EXPECT_TRUE(JsonChecker::accepts(text)) << text;
    EXPECT_EQ(miette::unicode::to_valid(text), text);
    EXPECT_FALSE(JsonChecker::accepts("{\"a\": }"));
    EXPECT_EQ(text_of(JsonReportHandler(), MietteDiagnostic("a\x01\"\\\n").with_url("u\"")),
              "{\"message\": \"a\\u0001\\\"\\\\\\n\",\"severity\": \"error\",\"causes\": [],\"url\": \"u\\\"\","
              "\"labels\": [],\"related\": []}");
}

TEST(Hostile, SpansAndOptionsOfAnySize) {
    constexpr std::size_t max = std::numeric_limits<std::size_t>::max();
    for (const SourceSpan span : {SourceSpan(max, max), SourceSpan(max, 0), SourceSpan(0, max), SourceSpan(3, max),
                                  SourceSpan(4, 0), SourceSpan(5, 0), SourceSpan(0, 0)}) {
        const auto d = MietteDiagnostic("oops").with_label(LabeledSpan::at(span, "x")).with_source_code("abcd");
        for (const std::size_t option : {std::size_t{0}, std::size_t{1}, std::size_t{100}}) {
            const auto handler = GraphicalReportHandler(GraphicalTheme::unicode())
                                     .with_width(option)
                                     .with_tab_width(option)
                                     .with_context_lines(option);
            EXPECT_NE(text_of(handler, d), "");
            EXPECT_NE(text_of(NarratableReportHandler().with_context_lines(option), d), "");
        }
    }
    // A theme made from nothing has no characters and no colors for the labels.
    const auto d = MietteDiagnostic("oops").with_label(LabeledSpan::at({0, 7}, "x")).with_source_code("abc\ndef\n");
    EXPECT_NE(text_of(GraphicalReportHandler(GraphicalTheme{}), d).find("oops"), std::string::npos);
}

TEST(Hostile, RandomDiagnostics) {
    std::mt19937 random(20261226); // NOLINT(cert-msc51-cpp): the same cases every time
    const auto below = [&](std::size_t n) { return std::uniform_int_distribution<std::size_t>(0, n - 1)(random); };
    const std::vector<std::string> pieces{"a",  "word ", "\n", "\r\n", "\r",   "\t",         "日本",   "\x1b[31m",
                                          "é", "\xFF",  "\xE6", "👩‍👩‍👧",  "\x1b", "\x1b]8;;", "1️⃣", " "};
    const auto text = [&] {
        std::string result;
        for (std::size_t i = below(20); i > 0; --i) {
            result += pieces[below(pieces.size())];
        }
        return result;
    };
    for (int i = 0; i < 2000; ++i) {
        const std::string source = text() + text();
        std::vector<LabeledSpan> labels;
        for (std::size_t n = below(6); n > 0; --n) {
            labels.push_back(LabeledSpan(below(4) == 0 ? std::optional<std::string>() : text(), below(source.size() + 3),
                                         below(source.size() + 3)));
        }
        const auto d = MietteDiagnostic(text()).with_help(text()).with_labels(labels).with_source_code(
            miette::NamedSource(text(), source));
        const auto handler = GraphicalReportHandler(below(2) == 0 ? GraphicalTheme::unicode() : GraphicalTheme::none())
                                 .with_width(below(90))
                                 .with_tab_width(below(9))
                                 .with_context_lines(below(4))
                                 .with_wrap_lines(below(4) != 0);
        for (const std::string& out : {text_of(handler, d), text_of(NarratableReportHandler(), d)}) {
            ASSERT_EQ(miette::unicode::to_valid(out), out);
        }
        ASSERT_TRUE(JsonChecker::accepts(text_of(JsonReportHandler(), d)));
    }
}

// --- MietteHandlerOpts --------------------------------------------------------------------------

using Variables = std::map<std::string, std::string>;

/** @brief A terminal that shows everything. */
const Variables full_terminal{{"COLORTERM", "truecolor"}, {"LANG", "en_US.UTF-8"}, {"WT_SESSION", "1"}};

/** @brief What a handler built for a terminal, or for a file, writes. */
std::string built(MietteHandlerOpts options, const Variables& variables, bool is_terminal = true) {
    const auto environment = [&](const char* name) {
        const auto it = variables.find(name);
        return it != variables.end() ? std::optional<std::string>(it->second) : std::nullopt;
    };
    const auto handler = miette::detail::HandlerBuilder::build(std::move(options), environment,
                                                               {.is_terminal = is_terminal}, is_terminal ? 40 : 0);
    return text_of(handler, MietteDiagnostic("a message that takes more than forty columns, but less than eighty")
                                .with_code("code")
                                .with_url("https://example.org"));
}

bool has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

TEST(MietteHandlerOpts, AsksTheTerminal) {
    const std::string full = built({}, full_terminal);
    EXPECT_TRUE(has(full, "\x1b[31m×\x1b[0m")) << full; // the terminal's own colors, though it has more
    EXPECT_TRUE(has(full, "\x1b]8;;https://example.org"));
    EXPECT_EQ(count(full, "│"), 2U) << full; // three lines of forty columns

    EXPECT_EQ(built({}, {}, false),
              "code (https://example.org)\n\n"
              "  × a message that takes more than forty columns, but less than eighty\n");
    EXPECT_TRUE(has(built({}, {{"TERM", "linux"}}), "\x1b[31mx\x1b[0m a message"));
    EXPECT_FALSE(has(built({}, {{"LANG", "C"}, {"TERM", "dumb"}}), "\x1b"));
}

TEST(MietteHandlerOpts, OptionsWin) {
    EXPECT_FALSE(has(built(MietteHandlerOpts().color(false).terminal_links(false), full_terminal), "\x1b"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().unicode(false), full_terminal), "\x1b[31mx\x1b[0m"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().unicode(true), {{"TERM", "linux"}}), "×"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().color(true), {}, false), "\x1b[31m×"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().terminal_links(true), {}, false), "\x1b]8;;"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().width(200), full_terminal), "forty columns, but less than eighty"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().width(30).wrap_lines(false), {}, false), "columns, but less than eighty"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().graphical_theme(GraphicalTheme::none()), full_terminal), "  x a"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().footer("the end"), {}, false), "\n\n  the end\n"));
}

TEST(MietteHandlerOpts, RgbColors) {
    using miette::RgbColors;
    const std::string rgb = "\x1b[38;2;255;30;30m×";
    const Variables basic{{"TERM", "xterm"}, {"LANG", "en_US.UTF-8"}};
    EXPECT_TRUE(has(built(MietteHandlerOpts().rgb_colors(RgbColors::Always), basic), rgb));
    EXPECT_TRUE(has(built(MietteHandlerOpts().rgb_colors(RgbColors::Preferred), full_terminal), rgb));
    EXPECT_FALSE(has(built(MietteHandlerOpts().rgb_colors(RgbColors::Preferred), basic), rgb));
    EXPECT_FALSE(has(built(MietteHandlerOpts().rgb_colors(RgbColors::Never), full_terminal), rgb));
    EXPECT_FALSE(has(built(MietteHandlerOpts().rgb_colors(RgbColors::Always), {}, false), "\x1b[38"));
    EXPECT_TRUE(has(built(MietteHandlerOpts().rgb_colors(RgbColors::Always).color(true), {}, false), rgb));
}

TEST(MietteHandlerOpts, ChoosesTheHandler) {
    const std::string narrated = "Diagnostic severity: error";
    EXPECT_TRUE(has(built({}, {{"NO_GRAPHICS", "1"}}), narrated));
    EXPECT_FALSE(has(built({}, {{"NO_GRAPHICS", "0"}}), narrated));
    EXPECT_FALSE(has(built(MietteHandlerOpts().force_graphical(true), {{"NO_GRAPHICS", "1"}}), narrated));
    EXPECT_TRUE(has(built(MietteHandlerOpts().force_graphical(false), {}), narrated));
    EXPECT_TRUE(has(built(MietteHandlerOpts().force_graphical(true).force_narrated(true), {}), narrated));
    EXPECT_FALSE(has(built(MietteHandlerOpts().force_narrated(false), {{"NO_GRAPHICS", "1"}}), narrated));
    EXPECT_TRUE(has(built(MietteHandlerOpts().force_narrated(true).footer("the end"), {}), "\nthe end\n"));
}

/** @brief What the handler with these options writes, without color and 80 columns wide, whatever the terminal is. */
std::string plain(MietteHandlerOpts options, DiagnosticRef d) {
    return text_of(std::move(options).color(false).unicode(true).terminal_links(true).width(40).build(), d);
}

TEST(MietteHandlerOpts, PassesOnTheOtherOptions) {
    const auto handler = [] { return GraphicalReportHandler(GraphicalTheme::unicode_nocolor()).with_width(40); };
    Node cause{.name = "a-cause/with-a-word-that-is-longer-than-a-line-of-forty-columns/日本日本"};
    const Node d{.name = "top", .plain_cause = &cause, .others = {&cause}};
    const auto lines = MietteDiagnostic("m").with_label(LabeledSpan::at({5, 2}, "l")).with_source_code("1\n\t2\n\t3\n4\n5\n");

    EXPECT_EQ(plain(MietteHandlerOpts().without_cause_chain(), d), text_of(handler().without_cause_chain(), d));
    EXPECT_EQ(plain(MietteHandlerOpts().without_cause_chain().with_cause_chain(), d), text_of(handler(), d));
    EXPECT_EQ(plain(MietteHandlerOpts().break_words(false), d), text_of(handler().with_break_words(false), d));
    EXPECT_EQ(plain(MietteHandlerOpts().word_separator(miette::WordSeparator::AsciiSpace), d),
              text_of(handler().with_word_separator(miette::WordSeparator::AsciiSpace), d));
    EXPECT_EQ(plain(MietteHandlerOpts().word_splitter(miette::WordSplitter::NoHyphenation), d),
              text_of(handler().with_word_splitter(miette::WordSplitter::NoHyphenation), d));
    EXPECT_EQ(plain(MietteHandlerOpts().show_related_errors_as_nested(), d),
              text_of(handler().with_show_related_as_nested(true), d));
    EXPECT_EQ(plain(MietteHandlerOpts().show_related_errors_as_nested().show_related_errors_as_siblings(), d),
              text_of(handler(), d));
    EXPECT_EQ(plain(MietteHandlerOpts().tab_width(8), lines), text_of(handler().with_tab_width(8), lines));
    EXPECT_EQ(plain(MietteHandlerOpts().context_lines(0), lines), text_of(handler().with_context_lines(0), lines));
    EXPECT_NE(plain(MietteHandlerOpts().tab_width(8), lines), plain({}, lines));
    EXPECT_NE(plain(MietteHandlerOpts().context_lines(0), lines), plain({}, lines));
}

// --- parts that are rarely used -----------------------------------------------------------------

struct Linked {
    static constexpr const char* code = "a::b";
    static constexpr const char* url = "https://example.org";
    [[nodiscard]] static std::string message() { return "linked"; }
};

TEST(GraphicalReportHandler, UrlsCanBeTurnedOffAndOn) {
    const auto rendered = [](miette::GraphicalReportHandler handler) {
        std::string out;
        handler.render_report(out, Linked{});
        return out;
    };
    const auto handler = [] { return miette::GraphicalReportHandler(miette::GraphicalTheme::none()); };
    const std::string with_link = rendered(handler());
    const std::string without = rendered(handler().with_urls(false));
    EXPECT_NE(with_link.find("https://example.org"), std::string::npos);
    EXPECT_EQ(without.find("https://example.org"), std::string::npos);
    EXPECT_EQ(rendered(handler().with_urls(false).with_urls(true)), with_link);
    EXPECT_EQ(rendered(handler().without_cause_chain().with_cause_chain()), with_link);
}

struct MessageOnly final : miette::DiagnosticBase {
    [[nodiscard]] std::string message() const override { return "only a message"; }
};

TEST(DiagnosticBase, HasNothingByDefault) {
    const MessageOnly d;
    std::string plain;
    std::string based;
    miette::DebugReportHandler().render_report(plain, miette::MietteDiagnostic("only a message"));
    miette::DebugReportHandler().render_report(based, d);
    EXPECT_EQ(based, plain);
    EXPECT_FALSE(d.source_code() != nullptr || d.source().has_value() || d.exit_code().has_value());
    EXPECT_TRUE(d.related().empty());
}

} // namespace
