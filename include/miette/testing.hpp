/**
 * @file testing.hpp
 * @brief For tests of diagnostics: GoogleTest matchers (`miette::matchers::HasCode`, `HasLabel`, ...),
 * `miette::testing::render`, which draws a report the same everywhere, and `MIETTE_EXPECT_SNAPSHOT`.
 *
 * @code
 * #include <miette/testing.hpp>
 *
 * using namespace miette::matchers;
 *
 * TEST(Parse, WantsAString) {
 *     EXPECT_THAT(parse("version = 1.0"), IsErr(AllOf(HasCode("manifest::bad_version"),
 *                                                     HasLabel(10, 3, "this is a number"),
 *                                                     HasHelp(HasSubstr("quote it")))));
 * }
 * @endcode
 *
 * Only test programs should include it: it needs GoogleTest 1.12 or newer with GoogleMock, which the library doesn't depend on
 * otherwise. No other header includes it, and `import miette;` doesn't export it.
 */
#pragma once

#if defined(__has_include)
#if !__has_include(<gmock/gmock.h>)
#error "<miette/testing.hpp> needs GoogleTest with GoogleMock: put <gmock/gmock.h> on the include path"
#endif
#endif

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

#include <result/testing.hpp>

#include "miette.hpp"

namespace miette {

/** @brief Helpers for tests. */
namespace testing {

/**
 * @brief Draws a diagnostic the same way everywhere: without color and links, with Unicode characters, 80 columns wide. The
 * terminal, the environment and the hook don't matter.
 *
 * @param diagnostic the diagnostic, or a `Report`.
 * @return the drawing, which ends with a line end.
 */
[[nodiscard]] inline std::string render(DiagnosticRef diagnostic) {
    std::string out;
    GraphicalReportHandler(GraphicalTheme::unicode_nocolor()).with_width(80).with_links(false).render_report(out, diagnostic);
    return out;
}

} // namespace testing

/** @cond MIETTE_INTERNAL */
namespace detail {

/** @brief The base of the matchers for diagnostics, by which `HasCause` and `HasRelated` know them. */
struct DiagnosticMatcherBase {
    /** @brief Tells GoogleTest that this is a matcher. */
    using is_gtest_matcher = void;
};

/** @brief A matcher for a text. */
using TextMatcher = ::testing::Matcher<const std::string&>;

/** @brief Matches a value, and appends what the matcher says about it. */
template <class T>
bool explain_match(const ::testing::Matcher<T>& matcher, const std::remove_cvref_t<T>& value, std::ostream* out) {
    ::testing::StringMatchResultListener listener;
    const bool matches = matcher.MatchAndExplain(value, &listener);
    if (out != nullptr && !listener.str().empty()) {
        *out << ", " << listener.str();
    }
    return matches;
}

/**
 * @brief Implements a matcher from the function `matches(DiagnosticRef, std::ostream*)` of `Derived`, which says what it found,
 * and `describe(std::ostream&)`, which continues "has". When it doesn't match, the whole report is shown.
 */
template <class Derived>
struct DiagnosticMatcher : DiagnosticMatcherBase {
    /** @brief Whether a diagnostic of any type matches. */
    template <class D>
    bool MatchAndExplain(const D& diagnostic, ::testing::MatchResultListener* listener) const {
        static_assert(std::is_convertible_v<const D&, DiagnosticRef>,
                      "this matcher needs a diagnostic; for a miette::Result, put it in IsErr(...)");
        const DiagnosticRef d = diagnostic;
        const bool matches = static_cast<const Derived&>(*this).matches(d, listener->stream());
        if (!matches) {
            *listener << ", in this report:\n" << testing::render(d);
        }
        return matches;
    }
    /** @brief Describes a match. */
    void DescribeTo(std::ostream* os) const {
        *os << "has ";
        static_cast<const Derived&>(*this).describe(*os);
    }
    /** @brief Describes a mismatch. */
    void DescribeNegationTo(std::ostream* os) const {
        *os << "doesn't have ";
        static_cast<const Derived&>(*this).describe(*os);
    }
};

/** @brief `HasMessage`, `HasCode`, `HasHelp` and `HasUrl`. */
struct TextPartMatcher : DiagnosticMatcher<TextPartMatcher> {
    const char* name;                                    ///< What the part is called.
    std::optional<std::string> (*get)(DiagnosticRef d); ///< Reads the part.
    TextMatcher matcher;

    TextPartMatcher(const char* part, std::optional<std::string> (*reader)(DiagnosticRef), TextMatcher m)
        : name(part), get(reader), matcher(std::move(m)) {}

    bool matches(DiagnosticRef d, std::ostream* out) const {
        const std::optional<std::string> value = get(d);
        if (out != nullptr) {
            *out << (value.has_value() ? "whose " : "which has no ") << name;
            if (value.has_value()) {
                *out << " is " << ::testing::PrintToString(*value);
            }
        }
        return value.has_value() && explain_match<const std::string&>(matcher, *value, out);
    }
    void describe(std::ostream& os) const {
        os << "a " << name << " that ";
        matcher.DescribeTo(&os);
    }
};

/** @brief The name of a severity. */
[[nodiscard]] inline const char* severity_text(Severity severity) noexcept {
    return severity == Severity::Advice ? "Advice" : severity == Severity::Warning ? "Warning" : "Error";
}

/** @brief `HasSeverity`. */
struct SeverityMatcher : DiagnosticMatcher<SeverityMatcher> {
    Severity expected;

    explicit SeverityMatcher(Severity severity) : expected(severity) {}

    bool matches(DiagnosticRef d, std::ostream* out) const {
        if (out != nullptr) {
            *out << "whose severity is " << severity_text(d.severity());
        }
        return d.severity() == expected;
    }
    void describe(std::ostream& os) const { os << "the severity " << severity_text(expected); }
};

/** @brief The text under a label, if it can be read. */
[[nodiscard]] inline std::optional<std::string> text_under(const LabeledSpan& label, const SourceCode* source) {
    const SourceCode* in = label.source_code() != nullptr ? label.source_code() : source;
    if (in == nullptr) {
        return std::nullopt;
    }
    if (label.is_empty()) {
        return std::string();
    }
    const auto read = in->read_span(label.inner(), 0, 0);
    return read.is_ok() ? std::optional<std::string>((*read)->data()) : std::nullopt;
}

/** @brief `HasLabel` and `HasLabelOn`. */
struct LabelMatcher : DiagnosticMatcher<LabelMatcher> {
    std::optional<SourceSpan> span;     ///< Where the label must be.
    std::optional<TextMatcher> on;      ///< What must be under it.
    std::optional<TextMatcher> text;    ///< What it must say.

    LabelMatcher(std::optional<SourceSpan> where, std::optional<TextMatcher> under, std::optional<TextMatcher> says)
        : span(where), on(std::move(under)), text(std::move(says)) {}

    bool matches(DiagnosticRef d, std::ostream* out) const {
        std::ostringstream found;
        for (const LabeledSpan& label : d.labels()) {
            const std::optional<std::string> under = text_under(label, d.source_code());
            if ((!span.has_value() || label.inner() == *span) &&
                (!on.has_value() || (under.has_value() && on->Matches(*under))) &&
                (!text.has_value() || (label.label().has_value() && text->Matches(*label.label())))) {
                return true;
            }
            found << (found.view().empty() ? "" : ", ") << '(' << label.offset() << ", " << label.len();
            if (label.label().has_value()) {
                found << ", " << ::testing::PrintToString(*label.label());
            }
            found << ')';
            if (under.has_value()) {
                found << " on " << ::testing::PrintToString(*under);
            }
        }
        if (out != nullptr) {
            *out << (found.view().empty() ? "which has no labels" : "whose labels are ") << found.view();
        }
        return false;
    }
    void describe(std::ostream& os) const {
        os << "a label";
        if (span.has_value()) {
            os << " at offset " << span->offset() << " with length " << span->len();
        }
        if (on.has_value()) {
            os << " on source code that ";
            on->DescribeTo(&os);
        }
        if (text.has_value()) {
            os << " with a text that ";
            text->DescribeTo(&os);
        }
    }
};

/** @brief `HasCause` and `HasRelated`. */
struct OtherMatcher : DiagnosticMatcher<OtherMatcher> {
    bool cause; ///< Whether to look at the causes, or at the related diagnostics.
    ::testing::Matcher<DiagnosticRef> matcher;

    OtherMatcher(bool is_cause, ::testing::Matcher<DiagnosticRef> m) : cause(is_cause), matcher(std::move(m)) {}

    bool matches(DiagnosticRef d, std::ostream* out) const {
        std::ostringstream found;
        bool matched = false;
        const auto look_at = [&](DiagnosticRef other) {
            matched = matched || matcher.Matches(other);
            found << (found.view().empty() ? "" : ", ") << ::testing::PrintToString(other.message());
        };
        if (cause) {
            std::size_t count = 0; // they could go in a circle
            for (std::optional<DiagnosticRef> next = d.source(); next.has_value() && count < 100; next = next->source(), ++count) {
                look_at(*next);
            }
        } else {
            d.for_each_related(look_at);
        }
        if (out != nullptr && !matched) {
            const char* const what = cause ? "causes" : "related diagnostics";
            *out << (found.view().empty() ? "which has no " : "whose ") << what << (found.view().empty() ? "" : " are ")
                 << found.view();
        }
        return matched;
    }
    void describe(std::ostream& os) const {
        os << (cause ? "a cause that " : "a related diagnostic that ");
        matcher.DescribeTo(&os);
    }
};

/** @brief The matcher for a diagnostic that `m` means: itself, or one for the message. */
template <class M>
[[nodiscard]] ::testing::Matcher<DiagnosticRef> diagnostic_matcher(M&& m) {
    using Matcher = std::remove_cvref_t<M>;
    if constexpr (std::is_same_v<Matcher, ::testing::Matcher<DiagnosticRef>>) {
        return std::forward<M>(m);
    } else if constexpr (std::is_base_of_v<DiagnosticMatcherBase, Matcher>) {
        return ::testing::Matcher<DiagnosticRef>(std::forward<M>(m));
    } else {
        return TextPartMatcher("message", [](DiagnosticRef d) { return std::optional(d.message()); },
                               TextMatcher(std::forward<M>(m)));
    }
}

/** @brief A file without `\r`, which Git may add on Windows; or nothing when it can't be read. */
[[nodiscard]] inline std::optional<std::string> read_snapshot(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::erase(text, '\r');
    return text;
}

/** @brief What `MIETTE_EXPECT_SNAPSHOT` does. */
[[nodiscard]] inline ::testing::AssertionResult matches_snapshot(DiagnosticRef diagnostic, std::string_view name,
                                                                 const char* test_file) {
    const std::filesystem::path path =
        std::filesystem::path(test_file).parent_path() / "snapshots" / (std::string(name) + ".txt");
    std::string actual = testing::render(diagnostic);
    std::erase(actual, '\r');
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996) // getenv: _dupenv_s adds nothing here
#endif
    const char* const update = std::getenv("MIETTE_UPDATE_SNAPSHOTS"); // NOLINT(concurrency-mt-unsafe)
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
    if (update != nullptr && std::string_view(update) == "1") {
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        std::ofstream file(path, std::ios::binary);
        file << actual;
        file.close();
        return file ? ::testing::AssertionSuccess() : ::testing::AssertionFailure() << "can't write " << path.string();
    }
    const std::optional<std::string> expected = read_snapshot(path);
    if (!expected.has_value()) {
        return ::testing::AssertionFailure() << "there is no snapshot " << path.string()
                                             << "\nRun the test with MIETTE_UPDATE_SNAPSHOTS=1 to write this:\n" << actual;
    }
    if (*expected == actual) {
        return ::testing::AssertionSuccess();
    }
    const auto [old_end, new_end] = std::ranges::mismatch(*expected, actual);
    return ::testing::AssertionFailure() << "the report isn't that of " << path.string() << ", from line "
                                         << 1 + std::ranges::count(expected->begin(), old_end, '\n')
                                         << " on\nExpected:\n" << *expected << "Actual:\n" << actual
                                         << "If that is right, run the test with MIETTE_UPDATE_SNAPSHOTS=1";
}

} // namespace detail
/** @endcond */

/**
 * @brief GoogleTest matchers for diagnostics of any type, `Report` and `DiagnosticRef`, to use with `EXPECT_THAT`.
 *
 * Where one takes a text, that is a matcher for a `std::string` or the whole text. `IsOk`, `IsErr` and the others of
 * `result::matchers` that aren't about messages are here too, so this is the only namespace to use.
 */
namespace matchers {

using result::matchers::IsErr;
using result::matchers::IsNone;
using result::matchers::IsOk;
using result::matchers::IsSome;

/** @brief Matches a diagnostic with this message: the outermost one. */
[[nodiscard]] inline auto HasMessage(detail::TextMatcher message) {
    return detail::TextPartMatcher("message", [](DiagnosticRef d) { return std::optional(d.message()); }, std::move(message));
}
/** @brief Matches a diagnostic with this code. */
[[nodiscard]] inline auto HasCode(detail::TextMatcher code) {
    return detail::TextPartMatcher("code", [](DiagnosticRef d) { return d.code(); }, std::move(code));
}
/** @brief Matches a diagnostic with this help. */
[[nodiscard]] inline auto HasHelp(detail::TextMatcher help) {
    return detail::TextPartMatcher("help", [](DiagnosticRef d) { return d.help(); }, std::move(help));
}
/** @brief Matches a diagnostic with this URL. */
[[nodiscard]] inline auto HasUrl(detail::TextMatcher url) {
    return detail::TextPartMatcher("url", [](DiagnosticRef d) { return d.url(); }, std::move(url));
}
/** @brief Matches a diagnostic with this severity; one that doesn't say has `Severity::Error`. */
[[nodiscard]] inline auto HasSeverity(Severity severity) { return detail::SeverityMatcher(severity); }

/**
 * @brief Matches a diagnostic with a label at this place, whatever it says.
 *
 * @param offset the offset of the label, in bytes.
 * @param length its length, in bytes.
 */
[[nodiscard]] inline auto HasLabel(std::size_t offset, std::size_t length) {
    return detail::LabelMatcher(SourceSpan(offset, length), std::nullopt, std::nullopt);
}
/**
 * @brief Matches a diagnostic with a label at this place.
 *
 * @param offset the offset of the label, in bytes.
 * @param length its length, in bytes.
 * @param text what it says.
 */
[[nodiscard]] inline auto HasLabel(std::size_t offset, std::size_t length, detail::TextMatcher text) {
    return detail::LabelMatcher(SourceSpan(offset, length), std::nullopt, std::move(text));
}
/**
 * @brief Matches a diagnostic with a label on this source code, whatever the label says.
 *
 * @param source_text the source code under the label.
 */
[[nodiscard]] inline auto HasLabelOn(detail::TextMatcher source_text) {
    return detail::LabelMatcher(std::nullopt, std::move(source_text), std::nullopt);
}
/**
 * @brief Matches a diagnostic with a label on this source code.
 *
 * @param source_text the source code under the label.
 * @param text what the label says.
 */
[[nodiscard]] inline auto HasLabelOn(detail::TextMatcher source_text, detail::TextMatcher text) {
    return detail::LabelMatcher(std::nullopt, std::move(source_text), std::move(text));
}

/**
 * @brief Matches a diagnostic with such a cause, direct or not.
 *
 * @param cause the message of the cause, a matcher for the message, or one of the matchers here. For a combination of these,
 * write `testing::Matcher<miette::DiagnosticRef>(AllOf(...))`.
 */
template <class M>
[[nodiscard]] auto HasCause(M cause) {
    return detail::OtherMatcher(true, detail::diagnostic_matcher(std::move(cause)));
}
/**
 * @brief Matches a diagnostic with such a related diagnostic.
 *
 * @param related its message, a matcher for the message, or one of the matchers here: see `HasCause`.
 */
template <class M>
[[nodiscard]] auto HasRelated(M related) {
    return detail::OtherMatcher(false, detail::diagnostic_matcher(std::move(related)));
}

} // namespace matchers
} // namespace miette

/**
 * @def MIETTE_EXPECT_SNAPSHOT(diagnostic, name)
 * @brief Checks that `miette::testing::render(diagnostic)` is what is in the file `snapshots/<name>.txt` next to the test.
 *
 * With the environment variable `MIETTE_UPDATE_SNAPSHOTS=1`, it writes the file instead. Look at the difference before
 * committing it. More text can follow: `MIETTE_EXPECT_SNAPSHOT(report, "eof") << input;`.
 */
#define MIETTE_EXPECT_SNAPSHOT(diagnostic, name) EXPECT_TRUE(::miette::detail::matches_snapshot(diagnostic, name, __FILE__))
