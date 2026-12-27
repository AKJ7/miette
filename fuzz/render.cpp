// Renders diagnostics made from random bytes with every handler: no crash, no endless loop, and always UTF-8.
//
//   cx fuzz run render --time 60

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

#include "../src/unicode/text.hpp"

namespace {

/** @brief Takes numbers and texts from the input; zeros and empty texts when it is used up. */
class Input {
public:
    Input(const std::uint8_t* data, std::size_t size) : rest_(reinterpret_cast<const char*>(data), size) {}

    std::size_t number() {
        if (rest_.empty()) {
            return 0;
        }
        const auto byte = static_cast<unsigned char>(rest_.front());
        rest_.remove_prefix(1);
        return byte;
    }
    std::string text() {
        const std::string_view text = rest_.substr(0, number());
        rest_.remove_prefix(text.size() < rest_.size() ? text.size() : rest_.size());
        return std::string(text);
    }

private:
    std::string_view rest_;
};

struct Fuzzed {
    std::string text;
    std::string advice;
    miette::NamedSource src;
    std::vector<miette::LabeledSpan> spans;
    std::vector<miette::Fix> changes;
    std::vector<Fuzzed> others;

    [[nodiscard]] const std::string& message() const { return text; }
    [[nodiscard]] const std::string& help() const { return advice; }
    [[nodiscard]] const std::vector<miette::LabeledSpan>& labels() const { return spans; }
    [[nodiscard]] const std::vector<miette::Fix>& fixes() const { return changes; }
    [[nodiscard]] const std::vector<Fuzzed>& related() const { return others; }
    [[nodiscard]] const Fuzzed* diagnostic_source() const { return others.empty() ? nullptr : &others.front(); }
};

Fuzzed make(Input& input, int depth) {
    Fuzzed d{input.text(), input.text(), miette::NamedSource(input.text(), input.text()), {}, {}, {}};
    const miette::NamedSource other(input.text(), input.text());
    for (std::size_t n = input.number() % 6; n > 0; --n) {
        const std::size_t offset = input.number();
        const std::size_t length = input.number();
        miette::LabeledSpan label(input.text(), offset, length);
        const std::size_t kind = input.number();
        label = std::move(label).set_primary((kind & 1U) != 0);
        d.spans.push_back((kind & 2U) != 0 ? std::move(label).in(other) : std::move(label));
    }
    for (std::size_t n = input.number() % 3; n > 0; --n) {
        miette::Fix fix(input.text());
        for (std::size_t edits = input.number() % 4; edits > 0; --edits) {
            const std::size_t offset = input.number();
            const std::size_t length = input.number();
            fix = std::move(fix).replace({offset, length}, input.text());
        }
        d.changes.push_back(std::move(fix));
    }
    if (depth < 3) {
        for (std::size_t n = input.number() % 3; n > 0; --n) {
            d.others.push_back(make(input, depth + 1));
        }
    }
    return d;
}

void check(const miette::ReportHandler& handler, const Fuzzed& d) {
    std::string out;
    handler.debug(d, out);
    if (miette::unicode::to_valid(out) != out) {
        std::abort();
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    Input input(data, size);
    const std::size_t flags = input.number();
    auto handler =
        miette::GraphicalReportHandler((flags & 1U) != 0 ? miette::GraphicalTheme::unicode() : miette::GraphicalTheme::none())
            .with_width(input.number())
            .with_tab_width(input.number() % 16)
            .with_context_lines(input.number() % 8)
            .with_wrap_lines((flags & 2U) == 0)
            .with_break_words((flags & 4U) == 0)
            .with_show_related_as_nested((flags & 8U) != 0);
    const Fuzzed d = make(input, 0);
    check(handler, d);
    // The same source code in one of the languages.
    constexpr const char* languages[] = {"c", "c++", "rust", "python", "shell", "toml", "yaml", "json"};
    const auto painted = miette::MietteDiagnostic("m").with_labels(d.spans).with_source_code(
        miette::NamedSource(d.src).with_language(languages[flags >> 5U]));
    std::string out;
    std::move(handler).with_syntax_highlighting(miette::SyntaxHighlighter()).render_report(out, painted);
    if (miette::unicode::to_valid(out) != out) {
        std::abort();
    }
    check(miette::NarratableReportHandler(), d);
    check(miette::JsonReportHandler(), d);
    check(miette::DebugReportHandler(), d);
    return 0;
}
