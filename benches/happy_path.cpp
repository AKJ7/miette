// What returning a miette::Result costs when nothing goes wrong: the same chain of three functions with other error
// types. It should cost what result::Error costs, as both are one pointer.
//
//   cx bench --bench happy_path

#include <benchmark/benchmark.h>

#include <array>
#include <cstddef>
#include <system_error>

#include <miette/miette.hpp>

#if defined(__cpp_lib_expected)
#include <expected>
#endif

#if defined(_MSC_VER)
#define NOINLINE __declspec(noinline)
#else
#define NOINLINE [[gnu::noinline]]
#endif

namespace {

/** @brief The inputs, none of which is an error: that would be a negative number. */
constexpr std::array<int, 1024> inputs = [] {
    std::array<int, 1024> values{};
    for (std::size_t i = 0; i < values.size(); ++i) {
        values[i] = static_cast<int>(i * 7919 % 1000);
    }
    return values;
}();

/** @brief How each error is made. */
template <class E>
struct Make;
template <>
struct Make<miette::Report> {
    static miette::Report error() { return miette::report("negative"); }
};
template <>
struct Make<result::Error> {
    static result::Error error() { return result::Error("negative"); }
};
template <>
struct Make<std::error_code> {
    static std::error_code error() { return std::make_error_code(std::errc::invalid_argument); }
};

template <class E>
NOINLINE result::Result<int, E> innermost(int x) {
    if (x < 0) {
        return result::Err(Make<E>::error());
    }
    return result::Ok(x + 1);
}
template <class E>
NOINLINE result::Result<int, E> middle(int x) {
    RESULT_TRY_ASSIGN(int y, innermost<E>(x));
    return result::Ok(y * 2);
}
template <class E>
NOINLINE result::Result<int, E> outermost(int x) {
    RESULT_TRY_ASSIGN(int y, middle<E>(x));
    return result::Ok(y - 1);
}

template <class E>
void happy_path(benchmark::State& state) {
    for (auto _ : state) {
        int sum = 0;
        for (const int x : inputs) {
            const auto r = outermost<E>(x);
            sum += r.is_ok() ? *r : 0;
        }
        benchmark::DoNotOptimize(sum);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(inputs.size()));
}
BENCHMARK(happy_path<miette::Report>)->Name("happy_path/miette::Report");
BENCHMARK(happy_path<result::Error>)->Name("happy_path/result::Error");
BENCHMARK(happy_path<std::error_code>)->Name("happy_path/std::error_code");

// Without a Result: an int for the status, and the value through a reference.

NOINLINE int innermost_code(int x, int& out) {
    if (x < 0) {
        return 1;
    }
    out = x + 1;
    return 0;
}
NOINLINE int middle_code(int x, int& out) {
    if (const int status = innermost_code(x, out); status != 0) {
        return status;
    }
    out *= 2;
    return 0;
}
NOINLINE int outermost_code(int x, int& out) {
    if (const int status = middle_code(x, out); status != 0) {
        return status;
    }
    --out;
    return 0;
}

void return_codes(benchmark::State& state) {
    for (auto _ : state) {
        int sum = 0;
        for (const int x : inputs) {
            int value = 0;
            sum += outermost_code(x, value) == 0 ? value : 0;
        }
        benchmark::DoNotOptimize(sum);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(inputs.size()));
}
BENCHMARK(return_codes)->Name("happy_path/return codes");

#if defined(__cpp_lib_expected)

using Expected = std::expected<int, std::error_code>;

NOINLINE Expected innermost_expected(int x) {
    if (x < 0) {
        return std::unexpected(std::make_error_code(std::errc::invalid_argument));
    }
    return x + 1;
}
NOINLINE Expected middle_expected(int x) {
    const Expected y = innermost_expected(x);
    return y.has_value() ? Expected(*y * 2) : y;
}
NOINLINE Expected outermost_expected(int x) {
    const Expected y = middle_expected(x);
    return y.has_value() ? Expected(*y - 1) : y;
}

void expected(benchmark::State& state) {
    for (auto _ : state) {
        int sum = 0;
        for (const int x : inputs) {
            sum += outermost_expected(x).value_or(0);
        }
        benchmark::DoNotOptimize(sum);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(inputs.size()));
}
BENCHMARK(expected)->Name("happy_path/std::expected");

#endif

} // namespace

BENCHMARK_MAIN();
