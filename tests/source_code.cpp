// Offsets, spans and reading source code. The tests in `MietteSourceCode` and
// `SourceOffset.FromLocation` are ported from Rust's miette 7.6.0 (src/source_impls.rs and
// src/protocol.rs), under the Apache License 2.0 (LICENSE-miette).

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

using miette::MietteErrorKind;
using miette::NamedSource;
using miette::SourceOffset;
using miette::SourceSpan;
using miette::TextSource;

namespace {

constexpr std::size_t max_size = std::numeric_limits<std::size_t>::max();

/** @brief What `read_span` returned, in one comparable value. */
struct Read {
    std::string data;
    SourceSpan span;
    std::size_t line = 0;
    std::size_t column = 0;

    bool operator==(const Read&) const = default;
};

std::ostream& operator<<(std::ostream& out, const Read& r) {
    return out << '"' << r.data << "\" at " << r.span.offset() << '+' << r.span.len() << ", line " << r.line << ", column "
               << r.column;
}

Read read(const miette::SourceCode& source, SourceSpan span, std::size_t before, std::size_t after) {
    auto contents = source.read_span(span, before, after).unwrap();
    return {std::string(contents->data()), contents->span(), contents->line(), contents->column()};
}

bool out_of_bounds(const miette::SourceCode& source, SourceSpan span, std::size_t before = 0, std::size_t after = 0) {
    auto contents = source.read_span(span, before, after);
    return contents.is_err() && contents.unwrap_err().kind() == MietteErrorKind::OutOfBounds;
}

/** @brief A user's source, which makes its data when asked: the contents own it. */
class Digits final : public miette::SourceCode {
public:
    [[nodiscard]] result::Result<std::unique_ptr<miette::SpanContents>, miette::MietteError>
    read_span(const SourceSpan& span, std::size_t, std::size_t) const override {
        class Contents final : public miette::SpanContents {
        public:
            explicit Contents(SourceSpan span) : span_(span), data_(span.len(), '7') {}
            [[nodiscard]] std::string_view data() const override { return data_; }
            [[nodiscard]] SourceSpan span() const override { return span_; }
            [[nodiscard]] std::size_t line() const override { return 0; }
            [[nodiscard]] std::size_t column() const override { return span_.offset(); }
            [[nodiscard]] std::size_t line_count() const override { return 1; }

        private:
            SourceSpan span_;
            std::string data_;
        };
        if (span.offset() > 100) {
            return result::Err(miette::MietteError::io("no more digits"));
        }
        return result::Ok(std::unique_ptr<miette::SpanContents>(std::make_unique<Contents>(span)));
    }
};

} // namespace

// --- SourceSpan and SourceOffset ----------------------------------------------------------------

TEST(SourceSpan, Construction) {
    static_assert(SourceSpan(3, 4).offset() == 3 && SourceSpan(3, 4).len() == 4);
    static_assert(SourceSpan(SourceOffset(3), 4) == SourceSpan(3, 4));
    static_assert(SourceSpan(std::pair(std::size_t{3}, std::size_t{4})) == SourceSpan(3, 4));
    static_assert(SourceSpan::range(3, 7) == SourceSpan(3, 4));
    static_assert(SourceSpan::range(7, 3) == SourceSpan(7, 0));
    static_assert(SourceSpan(5) == SourceSpan(5, 0) && SourceSpan(SourceOffset(5)).is_empty());
    static_assert(SourceSpan() == SourceSpan(0, 0));
}

TEST(SourceSpan, ComparisonAndHash) {
    static_assert(SourceSpan(1, 9) < SourceSpan(2, 0) && SourceSpan(1, 1) < SourceSpan(1, 2));
    static_assert(SourceOffset(1) < SourceOffset(2));
    const std::unordered_set<SourceSpan> spans{{1, 2}, {2, 1}, {1, 2}};
    EXPECT_EQ(spans.size(), 2U);
    EXPECT_EQ(std::hash<SourceOffset>{}(7), std::hash<SourceOffset>{}(SourceOffset(7)));
}

TEST(SourceOffset, FromLocation) {
    const std::string_view source = "f\n\noo\r\nbar";
    const auto at = [&](std::size_t line, std::size_t column) {
        return SourceOffset::from_location(source, line, column).offset();
    };
    EXPECT_EQ(at(1, 1), 0U);
    EXPECT_EQ(at(1, 2), 1U);
    EXPECT_EQ(at(2, 1), 2U);
    EXPECT_EQ(at(3, 1), 3U);
    EXPECT_EQ(at(3, 2), 4U);
    EXPECT_EQ(at(3, 3), 5U);
    EXPECT_EQ(at(3, 4), 6U);
    EXPECT_EQ(at(4, 1), 7U);
    EXPECT_EQ(at(4, 2), 8U);
    EXPECT_EQ(at(4, 3), 9U);
    EXPECT_EQ(at(4, 4), 10U);
    EXPECT_EQ(at(5, 1), source.size());
}

TEST(SourceOffset, FromLocationCountsCharacters) {
    const std::string_view source = "\t\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80x\ny"; // tab, é, €, an emoji, x
    EXPECT_EQ(SourceOffset::from_location(source, 1, 2).offset(), 1U);
    EXPECT_EQ(SourceOffset::from_location(source, 1, 3).offset(), 3U);
    EXPECT_EQ(SourceOffset::from_location(source, 1, 4).offset(), 6U);
    EXPECT_EQ(SourceOffset::from_location(source, 1, 5).offset(), 10U);
    EXPECT_EQ(SourceOffset::from_location(source, 2, 1).offset(), 12U);
    EXPECT_EQ(SourceOffset::from_location("", 3, 3).offset(), 0U);
    EXPECT_EQ(SourceOffset::from_location("abc", 0, 0).offset(), 0U);
}

TEST(SourceOffset, FromCurrentLocation) {
    const auto missing = SourceOffset::from_current_location(std::source_location());
    ASSERT_TRUE(missing.is_err());
    EXPECT_EQ(missing.unwrap_err().kind(), MietteErrorKind::Io);
    EXPECT_FALSE(missing.unwrap_err().message().empty());

    const auto here = SourceOffset::from_current_location();
    if (here.is_ok()) { // the file may not be where the test runs
        EXPECT_EQ(here.unwrap().first, std::source_location::current().file_name());
        EXPECT_GT(here.unwrap().second.offset(), 0U);
    }
}

// --- read_span: miette's own tests --------------------------------------------------------------

TEST(MietteSourceCode, Basic) { EXPECT_EQ(read(TextSource("foo\n"), {0, 4}, 0, 0), (Read{"foo\n", {0, 4}, 0, 0})); }

TEST(MietteSourceCode, Shifted) { EXPECT_EQ(read(TextSource("foobar"), {3, 3}, 1, 1), (Read{"foobar", {0, 6}, 0, 0})); }

TEST(MietteSourceCode, Middle) {
    EXPECT_EQ(read(TextSource("foo\nbar\nbaz\n"), {4, 4}, 0, 0), (Read{"bar\n", {4, 4}, 1, 0}));
}

TEST(MietteSourceCode, MiddleOfLine) {
    EXPECT_EQ(read(TextSource("foo\nbarbar\nbaz\n"), {7, 4}, 0, 0), (Read{"bar\n", {7, 4}, 1, 3}));
}

TEST(MietteSourceCode, WithCrlf) {
    EXPECT_EQ(read(TextSource("foo\r\nbar\r\nbaz\r\n"), {5, 5}, 0, 0), (Read{"bar\r\n", {5, 5}, 1, 0}));
}

TEST(MietteSourceCode, WithContext) {
    EXPECT_EQ(read(TextSource("xxx\nfoo\nbar\nbaz\n\nyyy\n"), {8, 3}, 1, 1), (Read{"foo\nbar\nbaz\n", {4, 12}, 1, 0}));
}

TEST(MietteSourceCode, MultilineWithContext) {
    EXPECT_EQ(read(TextSource("aaa\nxxx\n\nfoo\nbar\nbaz\n\nyyy\nbbb\n"), {9, 11}, 1, 1),
              (Read{"\nfoo\nbar\nbaz\n\n", {8, 14}, 2, 0}));
}

TEST(MietteSourceCode, MultilineWithContextLineStart) {
    EXPECT_EQ(read(TextSource("one\ntwo\n\nthree\nfour\nfive\n\nsix\nseven\n"), {2, 0}, 2, 2),
              (Read{"one\ntwo\n\n", {0, 9}, 0, 0}));
}

// --- read_span: edges ---------------------------------------------------------------------------

TEST(SourceCode, ContextAtTheEdges) {
    const TextSource source("a\nb\nc\nd\ne");
    EXPECT_EQ(read(source, {0, 1}, 3, 0).data, "a");
    EXPECT_EQ(read(source, {0, 1}, 3, 1).data, "a\nb\n");
    EXPECT_EQ(read(source, {4, 1}, 3, 3).data, "a\nb\nc\nd\ne");
    EXPECT_EQ(read(source, {8, 1}, 1, 3), (Read{"d\ne", {6, 3}, 3, 0})); // no line end at the end
    EXPECT_EQ(read(source, {4, 1}, max_size, max_size).data, source.text());
}

TEST(SourceCode, EndOfText) {
    const TextSource source("ab\ncd");
    EXPECT_EQ(read(source, {5, 0}, 0, 0), (Read{"", {5, 0}, 1, 2}));
    EXPECT_EQ(read(source, {5, 0}, 1, 1).data, "ab\ncd");
    EXPECT_EQ(read(source, {5, 1}, 1, 1).data, "ab\ncd"); // one past the end, as in miette
    EXPECT_TRUE(out_of_bounds(source, {5, 2}));
    EXPECT_TRUE(out_of_bounds(source, {5, 2}, 1, 1));
    EXPECT_TRUE(out_of_bounds(source, {6, 0}));
    EXPECT_TRUE(out_of_bounds(source, {7, 0}, 1, 1));
}

TEST(SourceCode, HugeSpansAreOutOfBounds) {
    const TextSource source("ab\ncd");
    EXPECT_TRUE(out_of_bounds(source, {max_size, 0}));
    EXPECT_TRUE(out_of_bounds(source, {max_size, max_size}, 1, 1));
    EXPECT_TRUE(out_of_bounds(source, {1, max_size}, 1, 1));
}

TEST(SourceCode, EmptyText) {
    const TextSource source("");
    EXPECT_EQ(read(source, {0, 0}, 0, 0), (Read{"", {0, 0}, 0, 0}));
    EXPECT_EQ(read(source, {0, 0}, 2, 2), (Read{"", {0, 0}, 0, 0}));
    EXPECT_TRUE(out_of_bounds(source, {1, 1}));
}

// --- TextSource ---------------------------------------------------------------------------------

TEST(SourceCode, EveryKindOfTextReadsTheSame) {
    const std::string text = "foo\nbarbar\nbaz\n";
    const auto shared = std::make_shared<const std::string>(text);
    const std::vector<TextSource> sources{
        TextSource(text),                                       // owned
        TextSource(std::string_view(text)),                     // borrowed
        TextSource("foo\nbarbar\nbaz\n"),                       // a literal
        TextSource(std::vector<char>(text.begin(), text.end())), // bytes
        TextSource(shared),
        TextSource(std::make_shared<std::string>(text)),
    };
    for (const TextSource& source : sources) {
        EXPECT_EQ(source.text(), text);
        EXPECT_EQ(read(source, {7, 4}, 0, 0), (Read{"bar\n", {7, 4}, 1, 3}));
    }
    EXPECT_EQ(TextSource(shared).text().data(), shared->data());
}

TEST(SourceCode, NullTextIsEmpty) {
    EXPECT_EQ(TextSource(static_cast<const char*>(nullptr)).text(), "");
    EXPECT_EQ(TextSource(std::shared_ptr<const std::string>()).text(), "");
    const NamedSource named("n", std::shared_ptr<const miette::SourceCode>());
    EXPECT_EQ(read(named, {0, 0}, 0, 0).data, "");
}

TEST(SourceCode, CopiesAndMovesKeepTheText) {
    auto original = std::make_unique<TextSource>(std::string("short")); // short enough for the small-string buffer
    const TextSource copy = *original;
    const TextSource moved = std::move(*original);
    EXPECT_EQ(original->text(), "short");
    original.reset();
    EXPECT_EQ(copy.text(), "short");
    EXPECT_EQ(moved.text(), "short");
}

TEST(SourceCode, Concept) {
    static_assert(miette::source_code<TextSource>);
    static_assert(miette::source_code<const NamedSource&>);
    static_assert(miette::source_code<Digits>);
    static_assert(miette::source_code<std::string>);
    static_assert(miette::source_code<const std::string&>);
    static_assert(miette::source_code<std::string_view>);
    static_assert(miette::source_code<const char (&)[4]>);
    static_assert(miette::source_code<std::vector<char>>);
    static_assert(miette::source_code<std::shared_ptr<const std::string>>);
    static_assert(miette::source_code<std::shared_ptr<Digits>>);
    static_assert(!miette::source_code<int>);
    static_assert(!miette::source_code<std::vector<int>>);
}

// --- NamedSource and user sources ---------------------------------------------------------------

TEST(NamedSource, NameAndLanguage) {
    const NamedSource source = NamedSource("cx.toml", "a = 1\n").with_language("toml");
    EXPECT_EQ(source.name(), "cx.toml");
    EXPECT_EQ(source.language(), "toml");
    const auto contents = source.read_span({4, 1}, 0, 0).unwrap();
    EXPECT_EQ(contents->name(), "cx.toml");
    EXPECT_EQ(contents->language(), "toml");
    EXPECT_EQ(contents->data(), "1");
    EXPECT_EQ(contents->column(), 4U);
    EXPECT_EQ(contents->line_count(), 0U);
    EXPECT_FALSE(source.inner().read_span({4, 1}, 0, 0).unwrap()->name().has_value());
    EXPECT_FALSE(NamedSource("x", "y").read_span({0, 1}, 0, 0).unwrap()->language().has_value());
    EXPECT_TRUE(out_of_bounds(source, {40, 1}));
}

TEST(NamedSource, RenamesAnotherSource) {
    const NamedSource outer("outer", NamedSource("inner", "text"));
    EXPECT_EQ(outer.read_span({0, 1}, 0, 0).unwrap()->name(), "outer");
}

TEST(NamedSource, MovedFromSourceReadsNothing) {
    NamedSource source("n", "text");
    const NamedSource moved = std::move(source);
    EXPECT_EQ(read(moved, {0, 4}, 0, 0).data, "text");
    EXPECT_TRUE(out_of_bounds(source, {0, 4}));
}

TEST(NamedSource, UserSource) {
    const NamedSource source("digits", Digits());
    EXPECT_EQ(read(source, {3, 40}, 0, 0).data, std::string(40, '7')); // the contents own the data
    const auto error = source.read_span({101, 1}, 0, 0);
    ASSERT_TRUE(error.is_err());
    EXPECT_EQ(error.unwrap_err(), miette::MietteError::io("no more digits"));
}

// --- long texts ---------------------------------------------------------------------------------

/** @brief A text with every kind of line end, long enough that a source remembers where its lines are. */
std::string long_text(const char* end) {
    constexpr std::array<const char*, 8> parts{"ab", "\n", "\r\n", "\r", "\n\n", "x", "\r\r\n", "word "};
    std::string text;
    std::mt19937 random(7);
    while (text.size() < 5000) {
        text += parts[random() % parts.size()];
    }
    return text + end;
}

TEST(TextSource, RereadingALongTextChangesNothing) {
    for (const char* end : {"", "\n", "\r", "\r\n", "end"}) {
        const std::string text = long_text(end);
        // Reading all of it more than once makes the source look for the lines.
        const TextSource remembers(text);
        ASSERT_TRUE(remembers.read_span({0, text.size()}, 0, 0).is_ok());
        ASSERT_TRUE(remembers.read_span({0, text.size()}, 0, 0).is_ok());

        std::vector<std::size_t> offsets{0, 1, 2, 2500, max_size};
        for (std::size_t offset = 2600; offset < text.size() + 3; offset += offset < 2640 || offset > text.size() - 12 ? 1U : 97U) {
            offsets.push_back(offset);
        }
        for (const std::size_t offset : offsets) {
            for (const std::size_t length : {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{7}, std::size_t{400},
                                             text.size(), max_size}) {
                for (const auto& [before, after] : std::initializer_list<std::pair<std::size_t, std::size_t>>{
                         {0U, 0U}, {1U, 1U}, {3U, 0U}, {0U, 2U}, {max_size, max_size}}) {
                    const TextSource fresh(text); // its first read goes through the text
                    const auto expected = fresh.read_span({offset, length}, before, after);
                    const auto actual = remembers.read_span({offset, length}, before, after);
                    ASSERT_EQ(actual.is_ok(), expected.is_ok()) << offset << '+' << length;
                    if (expected.is_ok()) {
                        const miette::SpanContents& a = **actual;
                        const miette::SpanContents& e = **expected;
                        ASSERT_TRUE(a.data() == e.data() && a.span() == e.span() && a.line() == e.line() &&
                                    a.column() == e.column() && a.line_count() == e.line_count())
                            << offset << '+' << length << " with " << before << " and " << after << " lines around it";
                    }
                }
            }
        }
    }
}

TEST(TextSource, CopiesOfALongTextReadTheSame) {
    const std::string text = long_text("");
    TextSource source(text);
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(source.read_span({0, text.size()}, 0, 0).is_ok());
    }
    const TextSource copy = source;
    EXPECT_EQ(copy.read_span({4000, 3}, 1, 1).unwrap()->line(), source.read_span({4000, 3}, 1, 1).unwrap()->line());

    source = TextSource(std::string(4999, '\n') + "last");
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(source.read_span({4999, 4}, 0, 0).unwrap()->line(), 4999U);
    }
}

TEST(TextSource, ThreadsCanShareALongText) {
    const TextSource source(std::string(5000, '\n') + "last");
    std::vector<std::thread> threads;
    std::vector<std::size_t> lines(4);
    for (std::size_t& line : lines) {
        threads.emplace_back([&] {
            for (int i = 0; i < 20; ++i) {
                line = source.read_span({5000, 4}, 0, 0).unwrap()->line();
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    EXPECT_EQ(lines, std::vector<std::size_t>(4, 5000));
}

#if !defined(NDEBUG) && GTEST_HAS_DEATH_TEST
TEST(TextSourceDeathTest, NoticesThatBorrowedTextChanged) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    std::string text = std::string(5000, '\n') + "last";
    const TextSource source{std::string_view(text)};
    const auto line = [](const TextSource& of) { return of.read_span({5000, 4}, 0, 0).unwrap()->line(); };
    EXPECT_EQ(line(source), 5000U);
    text[0] = ' '; // nothing is remembered yet
    EXPECT_EQ(line(source), 4999U);
    EXPECT_EQ(line(source), 4999U);
    text[1] = ' ';
    EXPECT_DEATH(static_cast<void>(line(source)), "the text a TextSource borrows was changed");
    EXPECT_EQ(line(TextSource(std::string_view(text))), 4998U); // a new source
}
#endif

// --- SpanContents and MietteError ---------------------------------------------------------------

TEST(SpanContents, ReadyMade) {
    const auto contents =
        miette::MietteSpanContents::new_named("f", "data", {3, 4}, 1, 2, 5).with_language("C++");
    EXPECT_EQ(contents.name(), "f");
    EXPECT_EQ(contents.data(), "data");
    EXPECT_EQ(contents.span(), SourceSpan(3, 4));
    EXPECT_EQ(contents.line(), 1U);
    EXPECT_EQ(contents.column(), 2U);
    EXPECT_EQ(contents.line_count(), 5U);
    EXPECT_EQ(contents.language(), "C++");
    EXPECT_FALSE(miette::MietteSpanContents("data", {3, 4}, 1, 2, 5).name().has_value());
}

TEST(MietteError, IsADiagnostic) {
    static_assert(miette::diagnostic<miette::MietteError>);
    const auto bounds = miette::MietteError::out_of_bounds();
    EXPECT_EQ(bounds.message(), "The given offset is outside the bounds of its Source");
    EXPECT_EQ(bounds.code(), "miette::span_out_of_bounds");
    EXPECT_EQ(bounds.help(), "Double-check your spans. Do you have an off-by-one error?");
    EXPECT_TRUE(bounds.url().ends_with("#variant.OutOfBounds"));

    const auto io = miette::MietteError::io(std::make_error_code(std::errc::permission_denied));
    EXPECT_EQ(io.kind(), MietteErrorKind::Io);
    EXPECT_EQ(io.message(), std::make_error_code(std::errc::permission_denied).message());
    EXPECT_EQ(io.code(), "miette::io_error");
    EXPECT_FALSE(io.help().has_value());
    EXPECT_TRUE(io.url().ends_with("#variant.IoError"));
}
