// Wrapping: the expected lines are those of textwrap 0.16.1, which miette uses.

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "wrap/wrap.hpp"

using miette::wrap::fill;
using miette::wrap::indent;
using miette::wrap::Options;
using miette::wrap::WordSeparator;
using miette::wrap::WordSplitter;

namespace {

Options with_width(std::size_t width) { return {.width = width, .initial_indent = {}, .subsequent_indent = {}}; }

TEST(Fill, BreaksAtSpaces) {
    EXPECT_EQ(fill("the version must be a string", with_width(12)), "the version\nmust be a\nstring");
    EXPECT_EQ(fill("short", with_width(12)), "short");
    EXPECT_EQ(fill("", with_width(12)), "");
}

TEST(Fill, Indents) {
    const Options options{.width = 14, .initial_indent = "  × ", .subsequent_indent = "  │ "};
    EXPECT_EQ(fill("the version must be", options), "  × the\n  │ version\n  │ must be");
}

TEST(Fill, KeepsLineEnds) {
    EXPECT_EQ(fill("one\n\ntwo three", with_width(5)), "one\n\ntwo\nthree");
    EXPECT_EQ(fill("one\n", with_width(5)), "one\n");
}

TEST(Fill, SplitsLongWords) {
    EXPECT_EQ(fill("abcdefgh", with_width(3)), "abc\ndef\ngh");
    Options whole = with_width(3);
    whole.break_words = false;
    EXPECT_EQ(fill("abcdefgh ij", whole), "abcdefgh\nij");
}

TEST(Fill, SplitsAtHyphens) {
    EXPECT_EQ(fill("a well-known word", with_width(8)), "a well-\nknown\nword");
    Options options = with_width(8);
    options.word_separator = WordSeparator::AsciiSpace;
    options.word_splitter = WordSplitter::NoHyphenation;
    EXPECT_EQ(fill("a well-known", options), "a\nwell-kno\nwn");
}

TEST(Fill, BreaksBetweenWideCharacters) {
    EXPECT_EQ(fill("版本必须是字符串", with_width(8)), "版本必须\n是字符串");
    Options options = with_width(8);
    options.word_separator = WordSeparator::AsciiSpace;
    EXPECT_EQ(fill("版本 必须是", options), "版本\n必须是");
}

TEST(Fill, DoesNotCountEscapeSequences) {
    EXPECT_EQ(fill("\x1b[31mred\x1b[0m text", with_width(8)), "\x1b[31mred\x1b[0m text");
}

TEST(Fill, TakesAnyWidth) {
    EXPECT_EQ(fill("ab c", with_width(0)), "a\nb\nc");
    const Options options{.width = 1, .initial_indent = "    ", .subsequent_indent = "    "};
    EXPECT_EQ(fill("ab", options), "    \n    a\n    b"); // no room for a word on the first line
}

TEST(Fill, ReplacesWhatIsNotUtf8) { EXPECT_EQ(fill("a\xFF", with_width(8)), "a\xEF\xBF\xBD"); }

TEST(Indent, DoesNotWrap) {
    const Options options{.width = 4, .initial_indent = "  × ", .subsequent_indent = "  │ "};
    EXPECT_EQ(indent("a long first line\n\nthird", options), "  × a long first line\n  │\n  │ third");
}

} // namespace
