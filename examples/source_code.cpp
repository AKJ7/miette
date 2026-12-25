// Source code: who owns the text, lines and columns, and a source that isn't in memory.
//
//   cx run --example source_code

#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

// Text that is only made when a diagnostic is shown.
class Generated final : public miette::SourceCode {
public:
    explicit Generated(int lines) : lines_(lines) {}

    result::Result<std::unique_ptr<miette::SpanContents>, miette::MietteError>
    read_span(const miette::SourceSpan& span, std::size_t before, std::size_t after) const override {
        if (text_ == nullptr) {
            std::string text;
            for (int i = 1; i <= lines_; ++i) {
                text += "line " + std::to_string(i) + "\n";
            }
            text_ = std::make_unique<miette::TextSource>(std::move(text));
        }
        return text_->read_span(span, before, after);
    }

private:
    int lines_;
    mutable std::unique_ptr<miette::TextSource> text_; // must outlive the contents that were read
};

} // namespace

int main() {
    // Owned, shared or borrowed: a std::string is moved in, a string_view must outlive the source.
    const std::string text = "let x = 1;\nlet y = x + z;\n";
    const miette::NamedSource owned("main.rs", std::string(text));
    const miette::NamedSource shared("main.rs", std::make_shared<const std::string>(text));
    const miette::NamedSource borrowed("main.rs", std::string_view(text));

    // Offsets are in bytes. From a line and a column, both counted from 1:
    const auto offset = miette::SourceOffset::from_location(text, 2, 13);
    for (const auto& source : {owned, shared, borrowed}) {
        example::print(miette::MietteDiagnostic("unknown name")
                           .with_label(miette::LabeledSpan::at({offset, 1}, "not defined"))
                           .with_source_code(source));
    }

    // A span with the lines around it.
    const auto contents = owned.read_span({offset, 1}, 1, 0).unwrap();
    std::cout << contents->data() << "\nfrom line " << contents->line() + 1 << '\n';

    example::print(miette::MietteDiagnostic("made when needed")
                       .with_label(miette::LabeledSpan::at({7, 4}, "here"))
                       .with_source_code(miette::NamedSource("generated", Generated(3))));
}
