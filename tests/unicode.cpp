// UTF-8, display width, grapheme clusters and line breaks.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "unicode/text.hpp"

namespace unicode = miette::unicode;

namespace {

const std::string replaced = "\xEF\xBF\xBD"; // U+FFFD

/** @brief Appends a character as UTF-8. */
void append(std::string& text, std::uint32_t c) {
    const auto byte = [&text](std::uint32_t value) { text += static_cast<char>(value); };
    if (c < 0x80) {
        byte(c);
    } else if (c < 0x800) {
        byte(0xC0 | c >> 6);
        byte(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        byte(0xE0 | c >> 12);
        byte(0x80 | (c >> 6 & 0x3F));
        byte(0x80 | (c & 0x3F));
    } else {
        byte(0xF0 | c >> 18);
        byte(0x80 | (c >> 12 & 0x3F));
        byte(0x80 | (c >> 6 & 0x3F));
        byte(0x80 | (c & 0x3F));
    }
}

TEST(Decode, ReadsEverySize) {
    std::string text;
    const std::vector<std::uint32_t> characters{0, 0x7F, 0x80, 0x7FF, 0x800, 0xD7FF, 0xE000, 0xFFFF, 0x10000, 0x10FFFF};
    for (const std::uint32_t c : characters) {
        append(text, c);
    }
    std::size_t offset = 0;
    for (const std::uint32_t c : characters) {
        const unicode::Decoded d = unicode::decode(text, offset);
        EXPECT_TRUE(d.valid);
        EXPECT_EQ(static_cast<std::uint32_t>(d.c), c);
        offset += d.size;
    }
    EXPECT_EQ(offset, text.size());
    EXPECT_EQ(unicode::to_valid(text), text);
}

TEST(Decode, ReplacesWhatIsNotUtf8) {
    // One replacement per maximal subpart, as in the Unicode standard's examples.
    EXPECT_EQ(unicode::to_valid("a\x80z"), "a" + replaced + "z");                              // a lone continuation
    EXPECT_EQ(unicode::to_valid("\xE4\xB8"), replaced);                                        // cut off
    EXPECT_EQ(unicode::to_valid("\xE4\xB8z"), replaced + "z");                                 //
    EXPECT_EQ(unicode::to_valid("\xF0\x9F\x98"), replaced);                                    //
    EXPECT_EQ(unicode::to_valid("\xC0\xAF"), replaced + replaced);                             // too long for `/`
    EXPECT_EQ(unicode::to_valid("\xE0\x80\x80"), replaced + replaced + replaced);              //
    EXPECT_EQ(unicode::to_valid("\xED\xA0\x80"), replaced + replaced + replaced);              // a surrogate
    EXPECT_EQ(unicode::to_valid("\xF4\x90\x80\x80"), replaced + replaced + replaced + replaced); // above U+10FFFF
    EXPECT_EQ(unicode::to_valid("\xF5\xFF"), replaced + replaced);                             // never used
}

TEST(TrimEnd, RemovesUnicodeSpaces) {
    EXPECT_EQ(unicode::trim_end("a b \t\n\u00A0\u3000"), "a b");
    EXPECT_EQ(unicode::trim_end(" \u2003"), "");
    EXPECT_EQ(unicode::trim_end("a\u200B"), "a\u200B");
}

TEST(Width, CountsColumns) {
    EXPECT_EQ(unicode::display_width("abc"), 3U);
    EXPECT_EQ(unicode::display_width("e\u0301"), 1U);
    EXPECT_EQ(unicode::display_width("中文"), 4U);
    EXPECT_EQ(unicode::display_width("한국"), 4U);
    EXPECT_EQ(unicode::display_width("🎉"), 2U);
    EXPECT_EQ(unicode::display_width("─│╭"), 3U);
    EXPECT_EQ(unicode::display_width("\u200B\x01\x7F"), 0U);
    EXPECT_EQ(unicode::display_width("\xFF"), 1U);
    EXPECT_EQ(unicode::display_width(""), 0U);
}

TEST(Width, SkipsEscapeSequences) {
    EXPECT_EQ(unicode::display_width("\x1b[38;2;255;30;30mred\x1b[0m"), 3U);
    EXPECT_EQ(unicode::display_width("\x1b]8;;https://example.org\x1b\\link\x1b]8;;\x1b\\"), 4U);
    EXPECT_EQ(unicode::display_width("a\x1b[31"), 1U);
    EXPECT_EQ(unicode::display_width("a\x1b"), 1U);
}

TEST(Width, ExpandsTabs) {
    EXPECT_EQ(unicode::display_width("\t", 4, 0), 4U);
    EXPECT_EQ(unicode::display_width("ab\tc", 4, 0), 5U);
    EXPECT_EQ(unicode::display_width("\t", 4, 3), 1U);
    EXPECT_EQ(unicode::display_width("中\t", 4, 0), 4U);
    EXPECT_EQ(unicode::display_width("a\tb", 0, 0), 2U);
}

// Every case of the Unicode Character Database's own test.
TEST(Grapheme, PassesTheUnicodeTest) {
    std::ifstream file(std::filesystem::path(__FILE__).parent_path() / "data" / "GraphemeBreakTest.txt");
    ASSERT_TRUE(file.is_open());
    int cases = 0;
    for (std::string line; std::getline(file, line);) {
        // ÷ 0020 × 0308 ÷ 0020 ÷	# comment
        std::istringstream words(line.substr(0, line.find('#')));
        std::string text;
        std::vector<std::size_t> expected;
        for (std::string word; words >> word;) {
            if (word == "÷") {
                expected.push_back(text.size());
            } else if (word != "×") {
                append(text, static_cast<std::uint32_t>(std::stoul(word, nullptr, 16)));
            }
        }
        if (expected.empty()) {
            continue;
        }
        std::vector<std::size_t> breaks{0};
        while (breaks.back() < text.size()) {
            breaks.push_back(unicode::next_grapheme(text, breaks.back()));
        }
        EXPECT_EQ(breaks, expected) << line;
        ++cases;
    }
    EXPECT_EQ(cases, 1187);
}

TEST(LineBreaks, FollowUnicode) {
    using Offsets = std::vector<std::size_t>;
    EXPECT_EQ(unicode::line_breaks("ab cd"), (Offsets{3, 5}));
    EXPECT_EQ(unicode::line_breaks("a-b"), (Offsets{2, 3}));
    EXPECT_EQ(unicode::line_breaks("中文。"), (Offsets{3, 9})); // not before the full stop
    EXPECT_EQ(unicode::line_breaks("a\nb"), (Offsets{2, 3}));
    EXPECT_EQ(unicode::line_breaks("a\u00A0b"), Offsets{4});
    EXPECT_EQ(unicode::line_breaks("\xFF"), Offsets{1});
}

} // namespace
