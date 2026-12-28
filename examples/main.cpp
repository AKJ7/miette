// An error that main returns: RESULT_MAIN prints it to standard error, and exits with the status the diagnostic asks for.
//
//   cx run --example main -- "12 30 4"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <miette/miette.hpp>

namespace {

struct NotANumber {
    static constexpr std::string_view code = "sum::not_a_number";
    static constexpr int exit_code = 2; // without it, 1

    miette::NamedSource src;
    miette::Label<"this"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::string message() const { return "only numbers can be added"; }
};
static_assert(miette::check_diagnostic<NotANumber>());

miette::Result<int> sum(const std::string& text) {
    int total = 0;
    for (std::size_t at = text.find_first_not_of(' '); at != std::string::npos; at = text.find_first_not_of(' ', at)) {
        const std::size_t end = std::min(text.find(' ', at), text.size());
        int number = 0;
        const auto [rest, error] = std::from_chars(text.data() + at, text.data() + end, number);
        if (error != std::errc() || rest != text.data() + end) {
            return miette::Err(NotANumber{miette::NamedSource("arguments", text), {at, end - at}});
        }
        total += number;
        at = end;
    }
    return miette::Ok(total);
}

// The main function: with the command line, or without parameters.
miette::Result<> run(std::span<char*> args) {
    RESULT_TRY_ASSIGN(int total, sum(args.size() > 1 ? args[1] : "12 30 4x"));
    std::cout << total << '\n';
    return miette::Ok();
}

// The same output on every terminal, for the documentation. A program doesn't need this.
const auto hook = miette::set_hook([](miette::DiagnosticRef) {
    return std::make_unique<miette::MietteHandler>(
        miette::MietteHandlerOpts().color(false).unicode(true).terminal_links(false).width(80).force_graphical(true).build());
});

} // namespace

RESULT_MAIN(run)
