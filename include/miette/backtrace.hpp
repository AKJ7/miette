/**
 * @file backtrace.hpp
 * @brief Backtraces in reports, for programs that ask for them by including this header.
 *
 * `<miette/miette.hpp>` doesn't include it, because `std::stacktrace` isn't free: it needs C++23, and with GCC the
 * program has to be linked with `-lstdc++exp`. Include it in one source file of the program, and every report has a
 * backtrace when the user sets the environment variable `MIETTE_BACKTRACE=1`, or the program calls
 * `set_backtrace_style`:
 *
 * @code
 * #include <miette/backtrace.hpp>
 * @endcode
 *
 * Where the standard library has no `std::stacktrace`, the header compiles and does nothing;
 * `MIETTE_HAS_BACKTRACE` says which it is.
 */
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "report.hpp"
#include "report_handler.hpp"

/**
 * @def MIETTE_HAS_BACKTRACE
 * @brief 1 when reports can have a backtrace, and 0 when the standard library has no `std::stacktrace`.
 */
#if defined(__cpp_lib_stacktrace)
#define MIETTE_HAS_BACKTRACE 1
#include <stacktrace>
#else
#define MIETTE_HAS_BACKTRACE 0
#endif

namespace miette {

#if MIETTE_HAS_BACKTRACE

/** @cond MIETTE_INTERNAL */
namespace detail {

/** @brief A `std::stacktrace`. */
class CapturedStacktrace final : public Backtrace {
public:
    explicit CapturedStacktrace(std::stacktrace trace) noexcept : trace_(std::move(trace)) {}

    [[nodiscard]] std::size_t size() const noexcept override { return trace_.size(); }
    [[nodiscard]] BacktraceFrame frame(std::size_t index) const override {
        const std::stacktrace_entry& entry = trace_[static_cast<std::stacktrace::size_type>(index)];
        return {entry.description(), entry.source_file(), entry.source_line()};
    }
    [[nodiscard]] const std::stacktrace& trace() const noexcept { return trace_; }

private:
    std::stacktrace trace_;
};

/** @brief The `CaptureBacktrace` of this header. */
inline std::shared_ptr<const Backtrace> capture_stacktrace() {
    return std::make_shared<const CapturedStacktrace>(std::stacktrace::current());
}

/** @brief Registers it before `main` starts. */
inline const bool backtraces_registered = register_backtraces(&capture_stacktrace);

} // namespace detail
/** @endcond */

/**
 * @brief Where a report was made, as a `std::stacktrace`. Only where `MIETTE_HAS_BACKTRACE` is 1.
 *
 * @param report the report, which keeps the backtrace.
 * @return the backtrace, or null when none was captured.
 */
[[nodiscard]] inline const std::stacktrace* backtrace(MIETTE_LIFETIMEBOUND const Report& report) noexcept {
    // Only capture_stacktrace makes the backtraces of reports.
    const Backtrace* captured = report.node_backtrace().get();
    return captured != nullptr ? &static_cast<const detail::CapturedStacktrace*>(captured)->trace() : nullptr;
}

#endif

} // namespace miette
