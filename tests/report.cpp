// Report: ownership, wrapping, downcasts, chains and the macros.

#include <gtest/gtest.h>

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <ranges>
#include <source_location>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

#include "support/types.hpp"

using miette::DiagnosticRef;
using miette::MietteDiagnostic;
using miette::NamedSource;
using miette::Report;
using miette::Severity;
using test::BadVersion;
using test::Everything;
using test::OnlyMessage;

static_assert(sizeof(Report) == sizeof(void*));
static_assert(sizeof(miette::Result<int>) == 2 * sizeof(void*));
static_assert(!std::is_copy_constructible_v<Report> && std::is_nothrow_move_constructible_v<Report>);
static_assert(std::is_same_v<miette::Error, Report>);
static_assert(std::is_same_v<miette::Result<int>, result::Result<int, Report>>);
static_assert(miette::diagnostic<Report>);
static_assert(std::is_convertible_v<BadVersion, Report> && !std::is_convertible_v<int, Report>);
// A reference must not be mistaken for something to own.
static_assert(!std::is_constructible_v<Report, DiagnosticRef>);
static_assert(std::ranges::input_range<miette::Chain>);

namespace {

/** @brief A diagnostic that can only be moved. */
struct MoveOnly {
    std::unique_ptr<int> value;
    [[nodiscard]] std::string message() const { return "move only"; }
};

std::vector<std::string> messages(const miette::Chain& chain) {
    std::vector<std::string> result;
    for (const DiagnosticRef d : chain) {
        result.push_back(d.message());
    }
    return result;
}

BadVersion bad_version() { return {NamedSource("cx.toml", std::string("version = 1.0")), {10, 3}}; }

using Strings = std::vector<std::string>;

// --- what a report has --------------------------------------------------------------------------

TEST(Report, HasThePartsOfItsDiagnostic) {
    const Report report = Everything{};
    EXPECT_EQ(report.message(), "everything");
    EXPECT_EQ(report.code(), "42");
    EXPECT_EQ(report.severity(), Severity::Warning);
    EXPECT_EQ(report.help(), "help");
    EXPECT_EQ(report.url(), "https://example.org");
    EXPECT_EQ(report.source_code(), &report.downcast_ref<Everything>()->text);
    EXPECT_EQ(report.labels().size(), 2U);
    EXPECT_EQ(report.diagnostic_source()->message(), "the cause");
    EXPECT_EQ(report.source()->message(), "the plain cause");
    EXPECT_EQ(test::related_messages(report), (Strings{"first", "second"}));
    EXPECT_TRUE(report.diagnostic().is<Everything>());
}

TEST(Report, FromMessage) {
    const Report report = Report::msg("{not a format string}");
    EXPECT_EQ(report.message(), "{not a format string}");
    EXPECT_TRUE(report.is<MietteDiagnostic>());
    EXPECT_EQ(report.location().line(), __LINE__ - 3);
}

TEST(Report, ConvertedDiagnosticHasNoLocation) {
    const Report report = OnlyMessage{};
    EXPECT_EQ(report.location().line(), 0U);
}

TEST(Report, OwnsMoveOnlyDiagnostics) {
    Report report = MoveOnly{std::make_unique<int>(7)};
    Report moved = std::move(report);
    report = OnlyMessage{};
    EXPECT_EQ(*moved.downcast_ref<MoveOnly>()->value, 7);
    EXPECT_EQ(report.message(), "only a message");
}

TEST(Report, ConvertsToTheReferenceOfItsDiagnostic) {
    const Report report = OnlyMessage{};
    const DiagnosticRef d = report;
    EXPECT_EQ(d.downcast_ref<OnlyMessage>(), report.downcast_ref<OnlyMessage>());
}

TEST(Report, IsADiagnosticOfOthers) {
    struct Batch {
        std::vector<Report> reports;
        Report cause;
        [[nodiscard]] std::string message() const { return "batch"; }
        [[nodiscard]] const std::vector<Report>& related() const { return reports; }
        [[nodiscard]] const Report& diagnostic_source() const { return cause; }
    };
    Batch batch{{}, Everything{}};
    batch.reports.emplace_back(OnlyMessage{"one"});
    batch.reports.emplace_back(OnlyMessage{"two"});
    const Report report = std::move(batch);
    EXPECT_EQ(test::related_messages(report), (Strings{"one", "two"}));
    EXPECT_TRUE(report.diagnostic_source()->is<Everything>());
    EXPECT_EQ(messages(report.chain()), (Strings{"batch", "everything", "the plain cause"}));
}

// --- context ------------------------------------------------------------------------------------

TEST(ReportContext, KeepsTheInnerParts) {
    const Report report = Report(Everything{})
                              .wrap_err("one")
                              .wrap_err_with([] { return "two"; })
                              .context("three")
                              .with_context([] { return std::string("four"); });
    EXPECT_EQ(messages(report.chain()), (Strings{"four", "three", "two", "one", "everything", "the plain cause"}));
    EXPECT_EQ(report.root_cause().message(), "the plain cause");
    EXPECT_EQ(report.code(), "42");
    EXPECT_EQ(report.severity(), Severity::Warning);
    EXPECT_EQ(report.help(), "help");
    EXPECT_EQ(report.url(), "https://example.org");
    EXPECT_NE(report.source_code(), nullptr);
    EXPECT_EQ(report.labels().size(), 2U);
    EXPECT_EQ(test::related_messages(report), (Strings{"first", "second"}));
    // The parts are already shown with this one, so the cause isn't shown in full again.
    EXPECT_FALSE(report.diagnostic_source().has_value());
}

TEST(ReportContext, KeepsTheLocation) {
    const Report report = Report::msg("a").wrap_err("b").with_source_code("text");
    EXPECT_EQ(report.location().line(), __LINE__ - 1);
}

TEST(ReportSource, IsAddedBeforeOrAfterContext) {
    const auto labelled = [] {
        return Report(MietteDiagnostic("bad").with_label(miette::LabeledSpan::at({2, 1}, "here")).with_code("c"));
    };
    const Report before = labelled().with_source_code(NamedSource("a.txt", "a b c")).wrap_err("context");
    const Report after = labelled().wrap_err("context").with_source_code(NamedSource("a.txt", "a b c"));
    for (const Report* report : {&before, &after}) {
        ASSERT_NE(report->source_code(), nullptr);
        const auto contents = report->source_code()->read_span(report->labels().at(0).inner(), 0, 0);
        ASSERT_TRUE(contents.is_ok());
        EXPECT_EQ(contents.unwrap()->data(), "b");
        EXPECT_EQ(messages(report->chain()), (Strings{"context", "bad"}));
        EXPECT_EQ(report->code(), "c");
        EXPECT_TRUE(report->is<MietteDiagnostic>());
    }
}

TEST(ReportSource, OfTheDiagnosticWins) {
    const Report report = Report(bad_version()).with_source_code(NamedSource("other.toml", "other"));
    EXPECT_EQ(report.source_code(), &report.downcast_ref<BadVersion>()->source);
}

TEST(ReportSource, KeepsCausesAndRelated) {
    const Report report = Report(Everything{}).with_source_code("text");
    EXPECT_EQ(report.diagnostic_source()->message(), "the cause");
    EXPECT_EQ(report.source()->message(), "the plain cause");
    EXPECT_EQ(test::related_messages(report), (Strings{"first", "second"}));
}

// --- the original type --------------------------------------------------------------------------

TEST(ReportDowncast, FindsTheOriginalInWrappers) {
    Report report = Report(bad_version()).wrap_err("a").with_source_code("text").wrap_err("b");
    EXPECT_TRUE(report.is<BadVersion>());
    EXPECT_FALSE(report.is<OnlyMessage>());
    EXPECT_EQ(report.downcast_ref<OnlyMessage>(), nullptr);
    report.downcast_mut<BadVersion>()->span = {0, 1};
    EXPECT_EQ(report.labels().at(0).offset(), 0U);
}

TEST(ReportDowncast, TakesTheOriginalOut) {
    auto original = Report(MoveOnly{std::make_unique<int>(3)}).wrap_err("a").downcast<MoveOnly>();
    ASSERT_TRUE(original.is_ok());
    EXPECT_EQ(*std::move(original).unwrap().value, 3);
}

TEST(ReportDowncast, GivesTheReportBack) {
    auto original = Report(OnlyMessage{}).wrap_err("a").downcast<BadVersion>();
    ASSERT_TRUE(original.is_err());
    EXPECT_EQ(messages(original.error().chain()), (Strings{"a", "only a message"}));
}

// --- making reports -----------------------------------------------------------------------------

TEST(MakeReport, Formats) {
    const int port = 70000;
    const Report report = miette::report("port {} is out of {}", port, "range");
    EXPECT_EQ(report.message(), "port 70000 is out of range");
    EXPECT_EQ(report.location().line(), __LINE__ - 2);
}

TEST(MakeReport, TakesOptions) {
    const Report report = miette::report({.code = "net::timeout", .severity = Severity::Warning}, "no answer from {}", "x");
    EXPECT_EQ(report.location().line(), __LINE__ - 1);
    EXPECT_EQ(report.message(), "no answer from x");
    EXPECT_EQ(report.code(), "net::timeout");
    EXPECT_EQ(report.severity(), Severity::Warning);
}

TEST(MakeReport, TakesEveryOption) {
    const miette::LabeledSpan label = miette::LabeledSpan::at_offset(3, "a");
    // Variables with the names of the options can be arguments.
    const std::string code = "c";
    const Report report = miette::report({.code = code,
                                          .severity = Severity::Advice,
                                          .help = std::format("help {}", 1),
                                          .url = "u",
                                          .labels = {label}},
                                         "exit {}", code);
    EXPECT_EQ(*report.downcast_ref<MietteDiagnostic>(), MietteDiagnostic("exit c")
                                                            .with_code("c")
                                                            .with_severity(Severity::Advice)
                                                            .with_help("help 1")
                                                            .with_url("u")
                                                            .with_label(label));
    EXPECT_EQ(*miette::report({}, "m").downcast_ref<MietteDiagnostic>(), MietteDiagnostic("m"));
}

TEST(MakeReport, TakesADiagnostic) {
    OnlyMessage named{"named"};
    const Report report = miette::report(bad_version());
    EXPECT_EQ(report.location().line(), __LINE__ - 1);
    EXPECT_TRUE(report.is<BadVersion>());
    EXPECT_EQ(miette::report(named).message(), "named");
    EXPECT_EQ(named.text, "named"); // copied
}

miette::Result<int> half(int number) {
    MIETTE_ENSURE(number % 2 == 0, code = "math::odd", "{} is odd", number);
    if (number < 0) {
        MIETTE_BAIL("{} is negative", number);
    }
    return miette::Ok(number / 2);
}

miette::Result<> check(bool ok) {
    MIETTE_ENSURE(ok, OnlyMessage{"not ok"});
    return miette::Ok();
}

TEST(MakeReport, BailAndEnsureReturn) {
    EXPECT_EQ(half(4).unwrap(), 2);
    EXPECT_EQ(half(3).error().code(), "math::odd");
    EXPECT_EQ(half(3).error().message(), "3 is odd");
    EXPECT_EQ(half(-2).error().message(), "-2 is negative");
    EXPECT_STRNE(half(-2).error().location().file_name(), "");
    EXPECT_TRUE(check(true).is_ok());
    EXPECT_TRUE(check(false).error().is<OnlyMessage>());
}

} // namespace
