// Several problems at once, and a cause that has labels of its own.
//
//   cx run --example related

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

struct BadField {
    miette::NamedSource src;
    miette::Label<"not allowed"> value;
    std::string field;
    MIETTE_LABELS(value)

    std::string message() const { return "`" + field + "` is invalid"; }
};

// The related diagnostics can be of one type, or reports of any type.
struct InvalidForm {
    static constexpr std::string_view code = "form::invalid";
    std::vector<miette::Report> problems;

    std::string message() const { return std::to_string(problems.size()) + " fields are invalid"; }
    const std::vector<miette::Report>& related() const { return problems; }
};

// A cause that is a diagnostic: a renderer shows it in full, with its own source.
struct SubmitFailed {
    InvalidForm cause;

    std::string message() const { return "the form wasn't sent"; }
    const InvalidForm& diagnostic_source() const { return cause; }
};

} // namespace

int main() {
    const std::string text = "name=\nage=-3\n";
    const miette::NamedSource source("form", text);

    InvalidForm form;
    form.problems.emplace_back(miette::report("`name` is empty"));
    form.problems.emplace_back(BadField{source, {text.find("-3"), 2}, "age"});
    example::print(form);

    const miette::Report report = SubmitFailed{std::move(form)};
    example::print(report);
    if (const auto cause = report.diagnostic_source()) {
        example::print(*cause, "  ");
    }
}
