// Printing reports: the handlers, their options, and the hook that chooses one for the whole program.
//
//   cx run --example rendering

#include <format>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>

namespace {

struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";
    static constexpr std::string_view help = "quote it: version = \"1.0\"";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::string message() const { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

// A handler of your own: one line per diagnostic, as editors like it.
class OneLine final : public miette::ReportHandler {
public:
    void debug(miette::DiagnosticRef d, std::string& out) const override {
        out += d.code().value_or("error") + ": " + d.message() + '\n';
    }
};

} // namespace

int main() {
    // Once, before the first report. Without it, the terminal and the environment decide about everything.
    const auto installed = miette::set_hook([](miette::DiagnosticRef) {
        return std::make_unique<miette::MietteHandler>(
            miette::MietteHandlerOpts().color(false).unicode(true).width(80).context_lines(2).build());
    });
    if (installed.is_err()) {
        return 1;
    }

    const std::string text = "[package]\nname = \"demo\"\nversion = 1.0\nstandard = 20\n";
    const BadVersion bad_version{miette::NamedSource("cx.toml", text), {text.find("1.0"), 3}};
    const miette::Report report = miette::Report(bad_version).wrap_err("failed to load the package");

    std::cout << report << "\n\n";                  // the message
    std::cout << std::format("{:#}", report) << '\n'; // everything
    std::cout << miette::render(bad_version) << '\n'; // the same for a diagnostic that isn't in a report

    // Or use a handler directly.
    std::string out;
    miette::GraphicalReportHandler(miette::GraphicalTheme::none()).with_width(60).render_report(out, bad_version);
    out += '\n';
    miette::NarratableReportHandler().without_cause_chain().render_report(out, report);
    out += '\n';
    miette::JsonReportHandler().render_report(out, bad_version);
    out += "\n\n";
    miette::DebugReportHandler().render_report(out, miette::report("only a message"));
    out += '\n';
    OneLine().debug(report, out);
    std::cout << out;
}
