// <miette/testing.hpp>: the matchers, what they say when they don't match, and the snapshots.

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS // getenv
#endif
#include <gmock/gmock.h>
#include <gtest/gtest-spi.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>
#include <miette/testing.hpp>

#include "support/types.hpp"

using namespace miette::matchers; // NOLINT(google-build-using-namespace): as in the documentation
using testing::_;
using testing::AllOf;
using testing::HasSubstr;
using testing::Not;

namespace {

/** @brief A hook that nothing here may depend on; set before the first report, whichever test runs first. */
const bool has_json_hook =
    miette::set_hook([](miette::DiagnosticRef) { return std::make_unique<miette::JsonReportHandler>(); }).is_ok();

miette::Result<int> parse(const std::string& text) {
    const std::size_t at = text.find("1.0");
    if (at == std::string::npos) {
        return miette::Ok(1);
    }
    return miette::Err(miette::Report(test::BadVersion{miette::NamedSource("cx.toml", text), {at, 3}}));
}

/** @brief What a matcher says about a value. */
template <class T, class M>
std::string explain(const T& value, const M& matcher) {
    testing::StringMatchResultListener listener;
    const testing::Matcher<const T&> m(matcher);
    const bool matches = m.MatchAndExplain(value, &listener);
    return (matches ? "matches" : "doesn't match") + (listener.str().empty() ? std::string() : ": " + listener.str());
}

TEST(Matchers, WorkWithThoseOfResult) {
    EXPECT_THAT(parse("version = 1.0"), IsErr(AllOf(HasCode("cx::manifest::bad_version"), HasLabel(10, 3, "this is a number"),
                                                    HasHelp(HasSubstr("quote it")))));
    EXPECT_THAT(parse("version = \"2\""), IsOk(1));
    EXPECT_THAT(parse("version = 1.0"), Not(IsErr(HasCode("other"))));
}

TEST(Matchers, TakeAnyDiagnostic) {
    const test::Everything everything;
    const miette::Report report(miette::MietteDiagnostic("a message").with_code("c"));
    const miette::DiagnosticRef ref = report.diagnostic();
    EXPECT_THAT(everything, HasMessage("everything"));
    EXPECT_THAT(report, HasMessage(HasSubstr("mess")));
    EXPECT_THAT(ref, HasMessage("a message"));
    EXPECT_THAT(std::runtime_error("what"), HasMessage("what"));
}

TEST(Matchers, FindEveryPart) {
    const test::Everything d; // "some text"
    EXPECT_THAT(d, AllOf(HasCode("42"), HasHelp("help"), HasUrl(HasSubstr("example")), HasSeverity(miette::Severity::Warning)));
    EXPECT_THAT(d, AllOf(HasLabel(5, 4), HasLabel(5, 4, "second"), HasLabel(0, 4), Not(HasLabel(0, 4, _)), Not(HasLabel(5, 3))));
    EXPECT_THAT(d, AllOf(HasLabelOn("text"), HasLabelOn("some"), HasLabelOn("text", HasSubstr("sec")), Not(HasLabelOn("som")),
                         Not(HasLabelOn("some", _))));
    EXPECT_THAT(d, AllOf(HasCause("the plain cause"), HasCause(HasSubstr("plain")), Not(HasCause("everything"))));
    EXPECT_THAT(d, AllOf(HasRelated("first"), HasRelated(HasMessage("second")), Not(HasRelated("third"))));
    EXPECT_THAT(test::OnlyMessage{}, AllOf(Not(HasCode(_)), Not(HasHelp(_)), Not(HasUrl(_)), Not(HasCause(_)), Not(HasRelated(_)),
                                           Not(HasLabelOn(_)), HasSeverity(miette::Severity::Error)));
}

TEST(Matchers, FindCausesAtAnyDepth) {
    const miette::Report report = miette::Report(miette::MietteDiagnostic("inner").with_code("c")).wrap_err("b").wrap_err("a");
    EXPECT_THAT(report, AllOf(HasMessage("a"), HasCause("b"), HasCause("inner"), HasCause(HasCode("c"))));
    EXPECT_THAT(report, HasCause(testing::Matcher<miette::DiagnosticRef>(AllOf(HasCode("c"), HasMessage("inner")))));
}

TEST(Matchers, ReadLabelsInOtherSources) {
    EXPECT_THAT(miette::MietteDiagnostic("m").with_label(miette::LabeledSpan::at({1, 2}, "l").in(std::string("abcd"))),
                HasLabelOn("bc", "l"));
}

TEST(Matchers, SayWhatIsDifferentAndDrawTheReport) {
    const std::string text = "version = 1.0";
    const test::BadVersion d{miette::NamedSource("cx.toml", text), {10, 3}};
    const std::string drawn = ", in this report:\n" + miette::testing::render(d);
    EXPECT_EQ(explain(d, HasCode("x")), "doesn't match: whose code is \"cx::manifest::bad_version\"" + drawn);
    EXPECT_EQ(explain(d, HasUrl("x")), "doesn't match: which has no url" + drawn);
    EXPECT_EQ(explain(d, HasSeverity(miette::Severity::Advice)), "doesn't match: whose severity is Error" + drawn);
    EXPECT_EQ(explain(d, HasLabel(1, 2)),
              "doesn't match: whose labels are (10, 3, \"this is a number\") on \"1.0\"" + drawn);
    EXPECT_EQ(explain(d, HasCause("x")), "doesn't match: which has no causes" + drawn);
    EXPECT_EQ(explain(miette::Report(d).wrap_err("w").diagnostic(), HasCause("x")).find(
                  "doesn't match: whose causes are \"the version must be a string\""),
              0U);
    EXPECT_EQ(explain(test::Everything{}, HasRelated("x")).find("doesn't match: whose related diagnostics are \"first\", \"second\""),
              0U);
    EXPECT_NONFATAL_FAILURE(EXPECT_THAT(d, HasCode("x")), "Expected: has a code that is equal to \"x\"");
    EXPECT_NONFATAL_FAILURE(EXPECT_THAT(parse(text), IsErr(HasCode("x"))), "╰── this is a number");
}

TEST(Matchers, DescribeThemselves) {
    const auto describe = [](const auto& matcher) {
        return testing::DescribeMatcher<miette::DiagnosticRef>(matcher) + "; " +
               testing::DescribeMatcher<miette::DiagnosticRef>(matcher, true);
    };
    EXPECT_EQ(describe(HasSeverity(miette::Severity::Warning)), "has the severity Warning; doesn't have the severity Warning");
    EXPECT_EQ(describe(HasLabel(1, 2, "x")), "has a label at offset 1 with length 2 with a text that is equal to \"x\"; "
                                             "doesn't have a label at offset 1 with length 2 with a text that is equal to \"x\"");
    EXPECT_EQ(describe(HasRelated("x")), "has a related diagnostic that has a message that is equal to \"x\"; "
                                         "doesn't have a related diagnostic that has a message that is equal to \"x\"");
}

TEST(TestingRender, IsTheSameWhateverTheHook) {
    ASSERT_TRUE(has_json_hook);
    const miette::Report report(miette::MietteDiagnostic("m").with_code("c").with_url("https://example.org"));
    EXPECT_EQ(miette::testing::render(report), "c (https://example.org)\n\n  × m\n");
}

// --- snapshots ----------------------------------------------------------------------------------

TEST(Snapshots, CompareWithAFile) {
    const test::BadVersion d{miette::NamedSource("cx.toml", std::string("version = 1.0")), {10, 3}};
    MIETTE_EXPECT_SNAPSHOT(d, "bad_version") << "more text";
    if (std::getenv("MIETTE_UPDATE_SNAPSHOTS") != nullptr) {
        GTEST_SKIP() << "the files are being written";
    }
    const testing::AssertionResult changed =
        miette::detail::matches_snapshot(miette::Report(d).wrap_err("new"), "bad_version", __FILE__);
    EXPECT_FALSE(changed);
    EXPECT_THAT(changed.message(), AllOf(HasSubstr("from line 3 on"), HasSubstr("  × new\n"), HasSubstr("UPDATE_SNAPSHOTS=1")));
    const testing::AssertionResult missing = miette::detail::matches_snapshot(d, "missing", __FILE__);
    EXPECT_FALSE(missing);
    EXPECT_THAT(missing.message(), AllOf(HasSubstr("there is no snapshot"), HasSubstr("this is a number")));
}

} // namespace
