/**
 * @file report_handler.hpp
 * @brief `ReportHandler`, which turns diagnostics into text, and `set_hook`, with which a program chooses
 * the handler of its reports.
 *
 * @code
 * int main() {
 *     (void)miette::set_hook([](miette::DiagnosticRef) {
 *         return std::make_unique<miette::MietteHandler>(
 *             miette::MietteHandlerOpts().terminal_links(true).context_lines(2).build());
 *     });
 *     ...
 * }
 * @endcode
 */
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <miette/export.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"

namespace miette {

/** @brief A function in a `Backtrace`. What isn't known is empty, or 0. */
struct BacktraceFrame {
    std::string function;   ///< Its name, usually with the types of its parameters.
    std::string file{};     ///< The source file.
    std::size_t line = 0;   ///< The line in it.
};

/** @brief The functions that were running when a report was made: see `<miette/backtrace.hpp>`. */
class MIETTE_EXPORT Backtrace {
public:
    virtual ~Backtrace();

    /** @brief The number of functions. */
    [[nodiscard]] virtual std::size_t size() const noexcept = 0;
    /**
     * @brief One of the functions. This can be slow: it may read the debug information.
     *
     * @param index less than `size()`; 0 is the innermost function.
     */
    [[nodiscard]] virtual BacktraceFrame frame(std::size_t index) const = 0;

protected:
    Backtrace() = default;
    Backtrace(const Backtrace&) = default;
    Backtrace(Backtrace&&) = default;
    Backtrace& operator=(const Backtrace&) = default;
    Backtrace& operator=(Backtrace&&) = default;
};

/**
 * @brief Whether reports have a backtrace, and what it shows: Rust's `std::panic::BacktraceStyle`. For programs that
 * include `<miette/backtrace.hpp>`; others have none.
 */
enum class BacktraceStyle {
    Off,   ///< There is none.
    Short, ///< Without the functions of `miette` and `result`, and up to `main`.
    Full,  ///< Everything.
};

/**
 * @brief Which backtraces the reports made from now on have.
 *
 * It is what `set_backtrace_style` was given, or else depends on the environment variable `MIETTE_BACKTRACE`, or
 * `RUST_BACKTRACE` if that isn't set: `0` is `Off`, `full` is `Full` and any other value `Short`. They are read once.
 */
[[nodiscard]] MIETTE_EXPORT BacktraceStyle backtrace_style() noexcept;

/**
 * @brief Decides whether reports have a backtrace, whatever the environment says.
 *
 * @param style for example `BacktraceStyle::Short` in debug builds.
 */
MIETTE_EXPORT void set_backtrace_style(BacktraceStyle style) noexcept;

/**
 * @brief Turns a diagnostic into text: Rust's trait of the same name.
 *
 * Every `Report` has one, from the hook. A handler may be used by several threads at once through its
 * const functions.
 */
class MIETTE_EXPORT ReportHandler {
public:
    virtual ~ReportHandler();

    /**
     * @brief Writes everything about a diagnostic: what `{:#}` prints.
     *
     * @param diagnostic the diagnostic.
     * @param out the text is appended to it, in UTF-8.
     */
    virtual void debug(DiagnosticRef diagnostic, std::string& out) const = 0;
    /**
     * @brief Writes a diagnostic in short: what `{}` prints. By default, its message.
     *
     * @param diagnostic the diagnostic.
     * @param out the text is appended to it, in UTF-8.
     */
    virtual void display(DiagnosticRef diagnostic, std::string& out) const;
    /**
     * @brief Takes the backtrace of the report the handler was made for, before the handler is used. Only when there is
     * one: see `<miette/backtrace.hpp>`. By default, it is ignored.
     *
     * @param backtrace the backtrace, never null.
     */
    virtual void set_backtrace(std::shared_ptr<const Backtrace> backtrace);

protected:
    ReportHandler() = default;
    ReportHandler(const ReportHandler&) = default;
    ReportHandler(ReportHandler&&) = default;
    ReportHandler& operator=(const ReportHandler&) = default;
    ReportHandler& operator=(ReportHandler&&) = default;
};

/**
 * @brief Makes the handler of a new report. It is given the report's diagnostic, and may be called by
 * several threads at once.
 *
 * A null handler stands for the default one. The function must not make reports itself.
 */
using HookFn = std::function<std::unique_ptr<ReportHandler>(DiagnosticRef)>;

/** @brief Why `set_hook` failed: there is a hook already. It is a diagnostic. */
struct InstallError {
    /** @brief What went wrong. */
    [[nodiscard]] static std::string_view message() noexcept {
        return "cannot install provided ErrorHook, a hook has already been installed";
    }
};

/**
 * @brief Chooses the handler of every report made from now on. Call it once, at the start of `main`.
 *
 * Without it, reports have a `MietteHandler` with the default options. The first report settles that, so
 * this fails after it.
 *
 * @param hook makes the handler of each report.
 * @return an `InstallError` when a hook was set, or a report was made, before.
 */
MIETTE_EXPORT result::Result<void, InstallError> set_hook(HookFn hook);

namespace detail {

/** @brief The handler for a diagnostic, from the hook; never null. */
[[nodiscard]] MIETTE_EXPORT std::unique_ptr<ReportHandler> make_handler(DiagnosticRef diagnostic);
/** @brief Captures the current backtrace. */
using CaptureBacktrace = std::shared_ptr<const Backtrace> (*)();

/** @brief Gives the library, which may be built without `std::stacktrace`, a way to capture backtraces. */
MIETTE_EXPORT bool register_backtraces(CaptureBacktrace capture) noexcept;

/** @brief The current backtrace, or null when the program or its user don't want one. */
[[nodiscard]] MIETTE_EXPORT std::shared_ptr<const Backtrace> capture_backtrace();

} // namespace detail
} // namespace miette
