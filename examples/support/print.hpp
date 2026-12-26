// Prints a diagnostic for the examples: the same on every terminal, without color and 80 columns wide. A program
// uses miette::eprint or std::format("{:#}", report) instead, which look at the terminal: see rendering.cpp.
#pragma once

#include <iostream>
#include <string>

#include <miette/miette.hpp>

namespace example {

/** @brief Prints a diagnostic of any type, and an empty line. */
inline void print(miette::DiagnosticRef d) {
    std::string text;
    miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor())
        .with_width(80)
        .with_links(false)
        .render_report(text, d);
    std::cout << text << '\n';
}

} // namespace example
