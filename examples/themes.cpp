// Styles and themes: the ready-made ones, and one of your own.
//
//   cx run --example themes

#include <iostream>
#include <string_view>

#include <miette/miette.hpp>

namespace {

void show(std::string_view name, const miette::GraphicalTheme& theme) {
    const miette::ThemeCharacters& c = theme.characters;
    std::cout << name << ": " << theme.styles.error.apply(c.error + " error") << ' '
              << theme.styles.warning.apply(c.warning + " warning") << ' '
              << theme.styles.advice.apply(c.advice + " advice") << ' '
              << theme.styles.link.apply(c.ltop + c.hbar + c.lbox + "cx.toml" + c.rbox);
    for (const miette::Style& highlight : theme.styles.highlights) {
        std::cout << ' ' << highlight.apply(c.underline + c.underbar + c.underline);
    }
    std::cout << '\n';
}

} // namespace

int main() {
    show("unicode", miette::GraphicalTheme::unicode());
    show("unicode_nocolor", miette::GraphicalTheme::unicode_nocolor());
    show("ascii", miette::GraphicalTheme::ascii());
    show("none", miette::GraphicalTheme::none());
    show("rgb and emoji", {miette::ThemeCharacters::emoji(), miette::ThemeStyles::rgb()});

    // Start from a ready-made theme and change what you like.
    miette::GraphicalTheme theme = miette::GraphicalTheme::unicode();
    theme.characters.error = "✗";
    theme.styles.error = {.foreground = miette::Color::rgb(255, 135, 0), .bold = true};
    show("custom", theme);

    // The nearest color a terminal with fewer colors has.
    theme.styles.error = theme.styles.error.downgraded(miette::ColorLevel::Ansi256);
    show("custom, 256 colors", theme);
}
