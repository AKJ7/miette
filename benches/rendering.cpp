// What printing costs, for sources and numbers of labels up to those of a big file with many problems. The time must
// not grow with the product of the two.
//
//   cx bench --bench rendering

#include <benchmark/benchmark.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

namespace {

/** @brief A source of `lines` lines. */
std::string source_of(std::size_t lines) {
    std::string text;
    for (std::size_t i = 0; i < lines; ++i) {
        text += "    let value_" + std::to_string(i) + " = compute(" + std::to_string(i * 31) + ", \"text\");\n";
    }
    return text;
}

struct Problems {
    miette::NamedSource src;
    std::vector<miette::LabeledSpan> spans;

    [[nodiscard]] static std::string message() { return "some of these values are never used"; }
    [[nodiscard]] static std::string help() { return "remove them, or start their names with an underscore"; }
    [[nodiscard]] const std::vector<miette::LabeledSpan>& labels() const { return spans; }
};

/** @brief `count` labels, evenly spread over a source of `lines` lines. */
Problems problems(std::size_t count, std::size_t lines) {
    std::string text = source_of(lines);
    std::vector<miette::LabeledSpan> spans;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t offset = text.find("value_", (text.size() / count * i) + (text.size() / count / 2));
        spans.push_back(miette::LabeledSpan::at(miette::SourceSpan(offset, 5), "never used"));
    }
    return {miette::NamedSource("big.rs", std::move(text)), std::move(spans)};
}

/** @brief Renders with a handler: the arguments are the number of labels and of lines. */
template <class Handler>
void render(benchmark::State& state, const Handler& handler) {
    const Problems d = problems(static_cast<std::size_t>(state.range(0)), static_cast<std::size_t>(state.range(1)));
    std::size_t bytes = 0;
    for (auto _ : state) {
        std::string out;
        handler.render_report(out, d);
        bytes += out.size();
        benchmark::DoNotOptimize(out);
    }
    state.SetBytesProcessed(static_cast<std::int64_t>(bytes));
}

void sizes(benchmark::Benchmark* b) {
    b->ArgNames({"labels", "lines"})->Unit(benchmark::kMicrosecond);
    b->Args({1, 10})->Args({1, 100'000})->Args({10, 100})->Args({10, 100'000})->Args({1000, 10'000})->Args({1000, 100'000});
}

BENCHMARK_CAPTURE(render, graphical, miette::GraphicalReportHandler(miette::GraphicalTheme::unicode()))->Apply(sizes);
BENCHMARK_CAPTURE(render, narratable, miette::NarratableReportHandler())->Apply(sizes);
BENCHMARK_CAPTURE(render, json, miette::JsonReportHandler())->Apply(sizes);

/** @brief Reads one line and its neighbours from the end of a source with that many lines. */
void read_span(benchmark::State& state) {
    const miette::TextSource source(source_of(static_cast<std::size_t>(state.range(0))));
    const miette::SourceSpan span(source.text().rfind("value_"), 5);
    for (auto _ : state) {
        auto contents = source.read_span(span, 1, 1);
        benchmark::DoNotOptimize(contents);
    }
}
BENCHMARK(read_span)->ArgName("lines")->Arg(100)->Arg(10'000)->Arg(100'000)->Unit(benchmark::kMicrosecond);

} // namespace

BENCHMARK_MAIN();
