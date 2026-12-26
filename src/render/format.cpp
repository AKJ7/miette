/**
 * @file format.cpp
 * @brief Printing reports.
 */
#include <miette/format.hpp>

#include <cstdio>

#include "../term/terminal.hpp"

namespace miette {

std::string detail::render_report(const Report& report) {
    std::string out;
    report.handler().debug(report.diagnostic(), out);
    return out;
}

std::string detail::display_report(const Report& report) {
    std::string out;
    report.handler().display(report.diagnostic(), out);
    return out;
}

void detail::write_to_stderr(const std::string& text) {
    static_cast<void>(term::console(stderr)); // makes a Windows console obey escape codes
    static_cast<void>(term::write(stderr, text));
}

std::string render(DiagnosticRef diagnostic) {
    std::string out;
    detail::make_handler(diagnostic)->debug(diagnostic, out);
    return out;
}

void eprint(DiagnosticRef diagnostic) { detail::write_to_stderr(render(diagnostic)); }

} // namespace miette
