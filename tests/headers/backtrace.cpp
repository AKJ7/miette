// A report with a real backtrace, for scripts/check-headers.sh.

#include <miette/backtrace.hpp>
#include <miette/miette.hpp>

#include <cstdio>

#if !MIETTE_HAS_BACKTRACE && defined(REQUIRE_STACKTRACE)
#error "the standard library has no std::stacktrace"
#endif

// Not in a namespace without a name, so that its name is known without debug information.
#if defined(__GNUC__)
[[gnu::noinline]]
#endif
miette::Report made_here(int number);

miette::Report made_here(int number) {
    miette::Report report = miette::report("oops {}", number);
    return report;
}

int main() {
    const miette::Report report = made_here(1).wrap_err("wrapped");
    std::puts(miette::render(report).c_str());
#if MIETTE_HAS_BACKTRACE
    const bool captured = miette::backtrace_style() != miette::BacktraceStyle::Off;
    return (miette::backtrace(report) != nullptr) == captured ? 0 : 1;
#else
    return 0;
#endif
}
