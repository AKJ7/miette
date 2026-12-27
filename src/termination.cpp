/**
 * @file termination.cpp
 * @brief What `main` returns, panics and uncaught exceptions. The report of a panic is that of Rust's miette 7.6.0,
 * src/panic.rs, under the Apache License 2.0 (LICENSE-miette), without its advice about `RUST_BACKTRACE`.
 */
#include <miette/termination.hpp>

#include <atomic>
#include <cstdlib>
#include <exception>
#include <format>
#include <string>

#include <miette/emitter.hpp>
#include <miette/format.hpp>
#include <miette/interop.hpp>

namespace miette {
namespace {

/** @brief Prints what Rust's `eprintln!("Error: {:?}", report)` does. */
void print_error(const std::string& rendered) { detail::write_to_stderr("Error: " + rendered + '\n'); }

/** @brief Sets a flag, and clears it at the end of the scope. */
class Raised {
public:
    explicit Raised(bool& flag) noexcept : flag_(flag) { flag_ = true; }
    Raised(const Raised&) = delete;
    Raised& operator=(const Raised&) = delete;
    ~Raised() { flag_ = false; }

private:
    bool& flag_;
};

/** @brief Prints the report of a panic. */
void print_panic(const result::PanicInfo& info) {
    const std::source_location& at = info.location;
    print_error(render(Report::msg(std::string(info.message), at)
                           .wrap_err(std::format("at {}:{}:{}", at.file_name(), at.line(), at.column()))
                           .wrap_err("Main thread panicked.")));
}

#if RESULT_HAS_EXCEPTIONS

/** @brief What a panic throws once it is printed, so that it isn't printed again when nothing catches it. */
class PrintedPanic final : public result::BadResultAccess {
public:
    using BadResultAccess::BadResultAccess;
};

/** @brief The terminate handler that was there before this library's; null when there was none. */
std::atomic<std::terminate_handler> previous_handler = nullptr;

/** @brief Whether the handler only writes the type and the `what()` of the exception, and aborts. */
bool only_prints([[maybe_unused]] std::terminate_handler handler) noexcept {
#if defined(__GLIBCXX__)
    return handler == &__gnu_cxx::__verbose_terminate_handler;
#else
    return false;
#endif
}

/** @brief Prints the exception in flight; returns whether that says all there is to say about it. */
bool print_exception() {
    bool described = true;
    Report report = [&]() -> Report {
        try {
            throw;
        } catch (result::ErrorException<Report>& e) {
            return std::move(e).error();
        } catch (const std::exception&) {
            return current_exception_report();
        } catch (...) {
            described = false;
            return current_exception_report();
        }
    }();
    print_error(render(std::move(report).wrap_err("uncaught exception")));
    return described;
}

/** @brief The terminate handler. */
[[noreturn]] void report_termination() {
    bool described = false;
    if (std::current_exception() != nullptr) {
        try {
            throw;
        } catch (const PrintedPanic&) {
            described = true;
        } catch (...) {
            try {
                described = print_exception();
            } catch (...) { // NOLINT(bugprone-empty-catch): the handler below still says something
            }
        }
    }
    const std::terminate_handler next = previous_handler.load();
    if (next != nullptr && !(described && only_prints(next))) {
        next();
    }
    std::abort();
}

#endif

} // namespace

int detail::end_with_report(const Report& report) {
    if (!report.diagnostic().is<EmittedErrors>()) { // whose message is printed already
        print_error(render(report));
    }
    return report.exit_code().value_or(1);
}

int detail::end_with_diagnostic(DiagnosticRef diagnostic) {
    if (!diagnostic.is<EmittedErrors>()) {
        print_error(render(diagnostic));
    }
    return diagnostic.exit_code().value_or(1);
}

void detail::report_panic(const result::PanicInfo& info) {
    // Printing calls the program's own code, which may panic too. That panic isn't printed.
    static thread_local bool printing = false;
#if RESULT_HAS_EXCEPTIONS
    if (!printing) {
        const Raised raised(printing);
        try {
            print_panic(info);
        } catch (...) {
            write_to_stderr("Error: " + std::string(info.message) + '\n');
        }
    }
    throw PrintedPanic(info.message, info.location);
#else
    if (!printing) {
        const Raised raised(printing);
        print_panic(info);
    }
    std::abort();
#endif
}

void detail::install_terminate_handler() noexcept {
#if RESULT_HAS_EXCEPTIONS
    if (const std::terminate_handler previous = std::set_terminate(&report_termination); previous != &report_termination) {
        previous_handler = previous;
    }
#endif
}

} // namespace miette
