// Printing: std::format, streams, render and DebugReportHandler.

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <format>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <type_traits>

#include <miette/miette.hpp>
#include <miette/testing.hpp>

#include "support/types.hpp"

using miette::DiagnosticRef;
using miette::LabeledSpan;
using miette::MietteDiagnostic;
using miette::Report;
using test::BadVersion;

namespace {

/** @brief Writes both texts in a way that is easy to recognize. */
class Marker final : public miette::ReportHandler {
public:
    void debug(DiagnosticRef d, std::string& out) const override { out += prefix + "debug:" + d.message(); }
    void display(DiagnosticRef d, std::string& out) const override { out += prefix + "display:" + d.message(); }

    std::string prefix;
};

/** @brief The other tests in this program want the same hook, whichever runs first. */
void use_marker() {
    static const bool installed =
        miette::set_hook([](DiagnosticRef) { return std::make_unique<Marker>(); }).is_ok();
    ASSERT_TRUE(installed);
}

BadVersion bad_version() { return {miette::NamedSource("cx.toml", std::string("version = 1.0")), {10, 3}}; }

TEST(Format, Report) {
    use_marker();
    const Report report = bad_version();
    EXPECT_EQ(std::format("{}", report), "display:the version must be a string");
    EXPECT_EQ(std::format("{:#}", report), "debug:the version must be a string");
    EXPECT_EQ(std::format("{:?}", report), "debug:the version must be a string");
    EXPECT_EQ(miette::render(report), "debug:the version must be a string");
    std::ostringstream stream;
    stream << report;
    EXPECT_EQ(stream.str(), "display:the version must be a string");
}

TEST(Format, AnyDiagnostic) {
    use_marker();
    const BadVersion bad = bad_version();
    EXPECT_EQ(std::format("{}", DiagnosticRef(bad)), "the version must be a string");
    EXPECT_EQ(std::format("{:#}", DiagnosticRef(bad)), "debug:the version must be a string");
    EXPECT_EQ(miette::render(bad), "debug:the version must be a string");
    EXPECT_EQ(miette::render(MietteDiagnostic("built")), "debug:built");
    std::ostringstream stream;
    stream << DiagnosticRef(bad);
    EXPECT_EQ(stream.str(), "the version must be a string");
}

TEST(Format, HandlerStaysWithTheReport) {
    use_marker();
    Report report = bad_version();
    static_cast<Marker&>(report.handler_mut()).prefix = "changed ";
    report = std::move(report).with_source_code("text").wrap_err("outer");
    EXPECT_EQ(miette::render(report), "changed debug:outer");
    EXPECT_EQ(static_cast<const Marker&>(report.handler()).prefix, "changed ");
#if defined(__cpp_exceptions)
    const auto thrown = miette::try_call([&] { std::move(report).throw_(); });
    EXPECT_EQ(miette::render(thrown.error()), "changed debug:outer");
#endif
}

TEST(Format, Eprint) {
    use_marker();
    testing::internal::CaptureStderr();
    miette::eprint(Report::msg("one"));
    miette::eprint(MietteDiagnostic("two"));
    EXPECT_EQ(testing::internal::GetCapturedStderr(), "debug:onedebug:two");
}

// --- a formatter must not change what an error is to `result` -----------------------------------

static_assert(!std::is_convertible_v<Report, result::Error> && !std::is_convertible_v<DiagnosticRef, result::Error>);

TEST(Format, ContextStillKeepsTheDiagnostic) {
    using namespace miette::matchers; // NOLINT(google-build-using-namespace)
    using ::testing::AllOf;
    const auto failed = result::Result<int, BadVersion>(result::in_place_err, bad_version()).context("outer");
    static_assert(std::is_same_v<decltype(failed), const miette::Result<int>>);
    EXPECT_THAT(failed, IsErr(HasCode("cx::manifest::bad_version")));
    const auto again = miette::Result<int>(result::in_place_err, bad_version()).context("outer");
    static_assert(std::is_same_v<decltype(again), const miette::Result<int>>);
    EXPECT_THAT(again, IsErr(AllOf(HasMessage("outer"), HasLabelOn("1.0"))));
}

// --- DebugReportHandler -------------------------------------------------------------------------

std::string debug(DiagnosticRef d) {
    std::string out;
    miette::DebugReportHandler().render_report(out, d);
    return out;
}

TEST(DebugReportHandler, ListsTheParts) {
    EXPECT_EQ(debug(MietteDiagnostic("only")), "Diagnostic { message: \"only\", severity: \"Error\" }\n");
    EXPECT_EQ(debug(MietteDiagnostic("a \"b\"\n")
                        .with_code("c::d")
                        .with_severity(miette::Severity::Advice)
                        .with_url("https://example.org")
                        .with_help("h\\")
                        .with_labels(std::vector{LabeledSpan::at({34, 3}, "l"), LabeledSpan::underline({1, 0})})),
              R"(Diagnostic { message: "a \"b\"\n", code: "c::d", severity: "Advice", url: "https://example.org", )"
              R"(help: "h\\", labels: "[LabeledSpan { label: Some(\"l\"), span: SourceSpan { offset: SourceOffset(34), )"
              R"(length: 3 }, primary: false }, LabeledSpan { label: None, span: SourceSpan { offset: SourceOffset(1), )"
              R"(length: 0 }, primary: false }]" })"
              "\n");
    EXPECT_EQ(debug(MietteDiagnostic("\x01 e\xCC\x81 \xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD")),
              "Diagnostic { message: \"\\u{1} e\\u{301} \xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD\", severity: \"Error\" }\n");
    const std::string everything = debug(test::Everything());
    EXPECT_NE(everything.find(", caused by: Diagnostic { message: \"the cause\", severity: \"Error\" } }\n"),
              std::string::npos)
        << everything;
}

} // namespace
