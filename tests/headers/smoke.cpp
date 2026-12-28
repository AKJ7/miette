// A program that uses the whole public API a little, without a test framework, for
// scripts/check-headers.sh to build in configurations the test suite doesn't have.

#include <miette/miette.hpp>

#include <cstdio>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>

namespace {

struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    [[nodiscard]] std::vector<miette::LabeledSpan> labels() const { return {span}; }

    [[nodiscard]] std::string message() const { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

bool check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "failed: %s\n", what);
    }
    return ok;
}

miette::Result<int> parse(bool ok) {
    if (!ok) {
        return miette::Err(miette::report({.code = "parse::eof"}, "unexpected {}", "end"));
    }
    return miette::Ok(1);
}

miette::Result<int> load(bool ok) {
    RESULT_TRY_ASSIGN(int value, parse(ok));
    RESULT_TRY_VOID(result::from_errc(std::errc{}));
    return miette::Ok(value + 1);
}

} // namespace

int main() {
    const BadVersion bad{miette::NamedSource("cx.toml", std::string("name = 1\nversion = 1.0\n")), {19, 3}};
    const miette::DiagnosticRef d = bad;
    const auto contents = d.source_code()->read_span(d.labels().at(0).inner(), 0, 0);
    const auto built = miette::report({.code = "parse::eof", .help = "add a `]`"}, "unexpected end after `{}`", "key");
    const std::runtime_error exception("boom");

    bool ok = check(d.code() == "cx::manifest::bad_version", "code");
    ok &= check(contents.is_ok() && contents.unwrap()->data() == "1.0" && contents.unwrap()->line() == 1, "read_span");
    ok &= check(d.source_code()->read_span({90, 1}, 1, 1).is_err(), "out of bounds");
    ok &= check(d.downcast_ref<BadVersion>() == &bad && !d.is<miette::MietteDiagnostic>(), "downcast");
    ok &= check(miette::DiagnosticRef(built).message() == "unexpected end after `key`", "report");
    ok &= check(miette::DiagnosticRef(exception).message() == "boom", "exception");

    const miette::Result<int> failed = load(false).context("failed to load");
    ok &= check(load(true).unwrap() == 2 && failed.is_err(), "RESULT_TRY");
    ok &= check(failed.error().code() == "parse::eof" && failed.error().is<miette::MietteDiagnostic>(), "Report");
    ok &= check(failed.error().into_result_error().to_string() == "failed to load: unexpected end", "chain");
    ok &= check(miette::into_diagnostic(std::errc::timed_out).is<std::errc>(), "into_diagnostic");
    ok &= check(miette::GraphicalTheme::ascii().styles.error.apply("x") == "\x1b[31mx\x1b[0m", "Style");

    ok &= check(miette::set_hook([](miette::DiagnosticRef) { return std::make_unique<miette::JsonReportHandler>(); }).is_err(),
                "set_hook");
    ok &= check(std::format("{}", failed.error()) == "failed to load", "std::format");
    ok &= check(!std::format("{:#}", failed.error()).empty() && !miette::render(bad).empty(), "render");
    std::string drawn;
    miette::GraphicalReportHandler(miette::GraphicalTheme::none()).render_report(drawn, bad);
    ok &= check(drawn.find("this is a number") != std::string::npos, "GraphicalReportHandler");
    std::string narrated;
    miette::NarratableReportHandler().render_report(narrated, bad);
    ok &= check(narrated.find("columns 11 to 13: this is a number") != std::string::npos, "NarratableReportHandler");
    std::string listed;
    miette::DebugReportHandler().render_report(listed, bad);
    ok &= check(listed.starts_with("Diagnostic { message: "), "DebugReportHandler");
    return ok ? 0 : 1;
}
