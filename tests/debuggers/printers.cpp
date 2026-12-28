// A program for the checks of the debugger views (scripts/check-debuggers.sh): it stops in `inspect` with one value of
// each kind in scope.

#include <string>
#include <string_view>
#include <system_error>

#include <miette/miette.hpp>

namespace app {

struct BadVersion {
    static constexpr std::string_view code = "manifest::bad_version";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::string message() const { return "the version must be a string"; }
};

} // namespace app

[[gnu::noinline]] void inspect() { asm volatile(""); }

int main() {
    const std::string text = "version = 1.0";
    const miette::SourceOffset offset(7);
    const miette::SourceSpan span(10, 3);
    const miette::LabeledSpan label = miette::LabeledSpan::at(span, "here");
    const miette::LabeledSpan underline = miette::LabeledSpan::underline(span);
    const miette::LabeledSpan primary = miette::LabeledSpan::new_primary_with_span("here", span);
    const miette::NamedSource source("cx.toml", text);
    const miette::LabeledSpan elsewhere = miette::LabeledSpan::at(span, "here").in(source);
    const miette::MietteDiagnostic plain("something broke");
    const miette::MietteDiagnostic full = miette::MietteDiagnostic("something broke")
                                              .with_code("app::broke")
                                              .with_severity(miette::Severity::Warning)
                                              .with_help("try again")
                                              .with_label(label);

    const miette::Report made = miette::report("port {} is out of range", 70000);
    const miette::Report wrapped = miette::Report(full).wrap_err("failed to load").wrap_err("failed to build");
    const miette::Report with_source = miette::Report(plain).with_source_code(source);
    const miette::Report own = miette::Report(app::BadVersion{source, {10, 3}}).wrap_err("failed to load");
    const miette::Report described = miette::into_diagnostic(std::string("only a text"));
    const miette::Report from_error = result::Error("inner").context("outer");
    miette::Report moved = miette::report("moved");
    const miette::Report target = std::move(moved);
    const miette::DiagnosticRef ref = full;
    inspect();
    return static_cast<int>(offset.offset() + span.len() + label.len() + underline.len() + primary.len() + elsewhere.len()) + (ref.code() && target.code());
}
