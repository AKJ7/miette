/**
 * @file termination.hpp
 * @brief How a program ends with an error: what `main` returns, panics and uncaught exceptions.
 *
 * @code
 * miette::Result<> run(std::span<char*> args) {
 *     miette::set_panic_hook();
 *     RESULT_TRY_ASSIGN(Config config, load(args[1]));
 *     return miette::Ok();
 * }
 * RESULT_MAIN(run)
 * @endcode
 */
#pragma once

#include <miette/export.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "report.hpp"

namespace miette {

namespace detail {

/** @brief Prints `Error: ` and the report to standard error; returns the exit status. */
[[nodiscard]] MIETTE_EXPORT int end_with_report(const Report& report);
/** @brief Prints `Error: ` and the diagnostic to standard error; returns the exit status. */
[[nodiscard]] MIETTE_EXPORT int end_with_diagnostic(DiagnosticRef diagnostic);

/** @brief The panic handler `set_panic_hook` installs. */
MIETTE_EXPORT void report_panic(const result::PanicInfo& info);
/** @brief Installs the terminate handler, which prints the uncaught exception. */
MIETTE_EXPORT void install_terminate_handler() noexcept;

} // namespace detail

/**
 * @brief Prints panics and uncaught exceptions as reports: Rust's `miette::set_panic_hook`.
 *
 * Call it once, at the start of `main`. From then on:
 *
 * - A **panic** of the `result` package, such as `unwrap()` on an `Err`, prints a report with the message and the
 *   place. What happens next is what `result` does by itself: it throws `result::BadResultAccess`, or aborts in a
 *   program without exceptions. It replaces a handler set with `result::set_panic_handler`.
 * - An **uncaught exception** prints a report too, in full when it carries one (`Report::throw_`, and
 *   `unwrap_or_throw()` on a `miette::Result`). Then the terminate handler that was there before runs, and the
 *   program aborts. With Visual Studio, every thread has a terminate handler of its own: call this in each thread whose
 *   exceptions should be printed.
 *
 * The reports go to standard error, through the handler `set_hook` chooses.
 */
inline void set_panic_hook() {
    result::set_panic_handler(&detail::report_panic); // here, for a program that has its own copy of `result`
    detail::install_terminate_handler();
}

} // namespace miette

/** @cond MIETTE_INTERNAL */

/**
 * @brief What `RESULT_MAIN` does with a report: it prints it to standard error, after `Error: `, and exits with the
 * diagnostic's `exit_code()`, or 1.
 */
template <>
struct result::termination<miette::Report> {
    /** @brief Prints the report and returns the exit status. */
    static int report(const miette::Report& error) { return miette::detail::end_with_report(error); }
};

/** @brief The same for a function that returns a diagnostic of its own type as the error. */
template <class E>
    requires miette::detail::reportable<E>
struct result::termination<E> {
    /** @brief Prints the diagnostic and returns the exit status. */
    static int report(const E& error) { return miette::detail::end_with_diagnostic(error); }
};

/** @endcond */
