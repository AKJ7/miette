// Syntax highlighting: the built-in highlighter, and one of your own.
//
//   cx run --example highlighting

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>

namespace {

// A highlighter of your own: it paints numbers. The state is made for each snippet, and sees its lines in order.
class Numbers final : public miette::Highlighter {
public:
    std::unique_ptr<miette::HighlighterState> start_highlighter_state(const miette::SpanContents&) const override {
        return std::make_unique<State>();
    }

private:
    class State final : public miette::HighlighterState {
    public:
        std::vector<miette::StyledSpan> highlight_line(std::string_view line) override {
            std::vector<miette::StyledSpan> spans;
            for (std::size_t at = line.find_first_of(digits); at != std::string_view::npos;) {
                const std::size_t end = std::min(line.find_first_not_of(digits, at), line.size());
                spans.push_back({{at, end - at}, {.foreground = miette::AnsiColor::Yellow}});
                at = line.find_first_of(digits, end);
            }
            return spans;
        }

    private:
        static constexpr std::string_view digits = "0123456789";
    };
};

// Prints the escape codes instead of the colors, so that they can be seen in the documentation.
void print(const miette::GraphicalReportHandler& handler, miette::DiagnosticRef d) {
    std::string text;
    handler.render_report(text, d);
    for (const char c : text) {
        std::cout << (c == '\x1b' ? std::string("^") : std::string(1, c));
    }
    std::cout << '\n';
}

} // namespace

int main() {
    // The language follows from the name; `with_language("toml")` sets it for a name that doesn't say.
    const miette::NamedSource source("cx.toml", "version = 10 # not a string\n");
    const auto d = miette::MietteDiagnostic("the version must be a string")
                       .with_label(miette::LabeledSpan::at({10, 2}, "this"))
                       .with_source_code(source);

    // For the whole program, in main. Without color, there is no highlighting either.
    const auto installed = miette::set_hook([](miette::DiagnosticRef) {
        return std::make_unique<miette::MietteHandler>(
            miette::MietteHandlerOpts().with_syntax_highlighting(miette::SyntaxHighlighter()).build());
    });
    if (installed.is_err()) {
        return 1;
    }

    const auto theme = miette::GraphicalTheme::unicode_nocolor();
    print(miette::GraphicalReportHandler(theme).with_syntax_highlighting(miette::SyntaxHighlighter()), d);

    // The same with a color of your own.
    miette::SyntaxStyles styles = miette::SyntaxStyles::ansi();
    styles.comment = {.italic = true};
    print(miette::GraphicalReportHandler(theme).with_syntax_highlighting(miette::SyntaxHighlighter(styles)), d);

    print(miette::GraphicalReportHandler(theme).with_syntax_highlighting(Numbers()), d);
}
