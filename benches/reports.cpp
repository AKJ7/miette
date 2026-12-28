// What an error costs: making a report, and adding context to it.
//
//   cx bench --bench reports

#include <benchmark/benchmark.h>

#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <miette/miette.hpp>

namespace {

struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";
    static constexpr std::string_view help = "quote it: version = \"1.0\"";

    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    [[nodiscard]] static std::string_view message() { return "the version must be a string"; }
};

/** @brief Measures making and destroying what `make` returns. */
template <class F>
void made(benchmark::State& state, F make) {
    for (auto _ : state) {
        auto error = make();
        benchmark::DoNotOptimize(error);
    }
}

BENCHMARK_CAPTURE(made, report, [] { return miette::report("port {} is out of range", 70000); });
BENCHMARK_CAPTURE(made, report_with_labels, [] {
    return miette::report({.code = "config::port",
                           .help = "use one below 65536",
                           .labels = {miette::LabeledSpan::at(miette::SourceSpan(7, 5), "this one")}},
                          "port {} is out of range", 70000);
});
BENCHMARK_CAPTURE(made, own_type, [] { return miette::Report(BadVersion{{34, 3}}); });
BENCHMARK_CAPTURE(made, result_error, [] { return result::fail("port {} is out of range", 70000); });
BENCHMARK_CAPTURE(made, error_code, [] { return std::make_error_code(std::errc::invalid_argument); });

BENCHMARK_CAPTURE(made, report_wrapped_3_times, [] {
    return miette::report("port {} is out of range", 70000)
        .wrap_err("failed to parse the configuration")
        .wrap_err("failed to load `server.conf`")
        .wrap_err("failed to start the server");
});
BENCHMARK_CAPTURE(made, result_error_wrapped_3_times, [] {
    return result::Error(std::string("port 70000 is out of range"))
        .context("failed to parse the configuration")
        .context("failed to load `server.conf`")
        .context("failed to start the server");
});

} // namespace

BENCHMARK_MAIN();
