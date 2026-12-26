/**
 * @file interop.hpp
 * @brief Turns other errors into a `Report`: `into_diagnostic`, the conversions `RESULT_TRY` uses,
 * `wrap_err` for results, and exceptions.
 *
 * In a function that returns a `miette::Result<T>`, `RESULT_TRY` accepts:
 *
 * | Error                                | The report has                                                  |
 * | ------------------------------------ | --------------------------------------------------------------- |
 * | any diagnostic                       | the diagnostic, whole                                           |
 * | `result::Error`, `BasicError<Kind>`  | its messages, as causes of each other                           |
 * | `std::error_code`                    | its message, and `<category>::<value>` as its code              |
 * | `std::errc`, other error code enums  | the same                                                        |
 * | `std::exception` and derived         | its `what()`                                                    |
 * | what `std::format` takes, or strings | the text                                                        |
 *
 * `report.downcast_ref<E>()` gives the original error back in every case.
 */
#pragma once

#include <concepts>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <source_location>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

#include <miette/export.hpp>
#include <result/error.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "detail/parts.hpp"
#include "diagnostic.hpp"
#include "format.hpp"
#include "report.hpp"

namespace miette {
namespace detail {

/** @brief An enumeration that converts to a `std::error_code` or a `std::error_condition`. */
template <class E>
concept error_enum = std::is_error_code_enum_v<E> || std::is_error_condition_enum_v<E>;

/** @brief An error that isn't a diagnostic, but has a text. */
template <class E>
concept describable = std::is_object_v<E> && std::is_move_constructible_v<E> && !std::convertible_to<E, Report> &&
                      !std::same_as<E, DiagnosticRef> && (error_enum<E> || is_plain_text<E>());

/** @brief A report of an error that isn't a diagnostic. */
template <describable E>
Report describe(E error) {
    std::string message;
    std::optional<std::string> code;
    if constexpr (error_enum<E>) {
        // Through the enum's own category, also for a condition such as std::errc.
        const auto describe_code = [&](const auto& value) {
            message = value.message();
            code = std::format("{}::{}", value.category().name(), value.value());
        };
        if constexpr (std::is_error_code_enum_v<E>) {
            describe_code(std::error_code(error));
        } else {
            describe_code(std::error_condition(error));
        }
    } else {
        message = to_text(error).value_or(std::string());
    }
    return Report(std::make_unique<DescribedNode<E>>(std::move(error), std::move(message), std::move(code)));
}

/** @brief An error that a `Report` can be made from. */
template <class E>
concept into_report = std::convertible_to<E, Report> || describable<std::remove_cvref_t<E>>;

} // namespace detail

// --- into_diagnostic ----------------------------------------------------------------------------

/** @brief The type of `into_diagnostic`. */
struct IntoDiagnostic {
    /**
     * @brief Makes a report of an error.
     *
     * @param error the error, copied or moved.
     */
    template <detail::into_report E>
    Report operator()(E&& error) const {
        if constexpr (std::convertible_to<E, Report>) {
            return std::forward<E>(error);
        } else {
            return detail::describe<std::remove_cvref_t<E>>(std::forward<E>(error));
        }
    }
};

/**
 * @brief Makes a report of any error that can describe itself: for `map_err`, and `transform_error` of
 * `std::expected`.
 *
 * @code
 * miette::Result<std::string> text = read_file(path).map_err(miette::into_diagnostic);
 * @endcode
 *
 * Diagnostics are kept whole.
 */
inline constexpr IntoDiagnostic into_diagnostic{};

} // namespace miette

/** @cond MIETTE_INTERNAL */

/** @brief Lets `RESULT_TRY` and `Err` turn an error that isn't a diagnostic into a `Report`. */
template <miette::detail::describable From>
struct result::error_from<miette::Report, From> {
    /** @brief The report. */
    static miette::Report convert(From error) { return miette::into_diagnostic(std::move(error)); }
};

/** @brief Lets `context` and `with_context` of a `Result` keep a `Report`. */
template <>
struct result::detail::context_traits<miette::Report> {
    using error = miette::Report;
    static error convert(miette::Report report) noexcept { return report; }
};

/**
 * @brief Lets `context` and `with_context` turn a diagnostic into a `Report`, unless it converts to a
 * `result::Error`: the package has its own rule for those.
 */
template <class E>
    requires(miette::detail::reportable<E> && !result::detail::error_constructible<result::Error, E>)
struct result::detail::context_traits<E> {
    using error = miette::Report;
    static error convert(E diagnostic) { return diagnostic; }
};

/** @endcond */

namespace miette {

// --- wrap_err -----------------------------------------------------------------------------------

namespace detail {

/** @brief A `Result` or a `std::expected`, whose error a `Report` can be made from. */
template <class R>
concept fallible = requires { typename std::remove_cvref_t<R>::error_type; } &&
                   requires(R&& r) { static_cast<R&&>(r).error(); } &&
                   into_report<typename std::remove_cvref_t<R>::error_type>;

/** @brief A `std::optional` or a `result::Option`. */
template <class R>
concept maybe = !fallible<R> && optional_like<std::remove_cvref_t<R>> &&
                requires { typename std::remove_cvref_t<R>::value_type; };

/** @brief The `miette::Result` that `wrap_err` makes of an `R`. */
template <class R>
using wrapped_t = Result<typename std::remove_cvref_t<R>::value_type>;

} // namespace detail

/**
 * @brief Adds a message to the error of a result: Rust's `result.wrap_err_with(...)`.
 *
 * @param result a `Result` or a `std::expected`; an error that isn't a report becomes one.
 * @param message a function that returns the message, called only for an error.
 * @return the value, or the error wrapped as by `Report::wrap_err`.
 */
template <detail::fallible R, std::invocable F>
[[nodiscard]] detail::wrapped_t<R> wrap_err_with(R&& result, F&& message) {
    using Wrapped = detail::wrapped_t<R>;
    bool ok = false;
    if constexpr (requires { result.is_ok(); }) {
        ok = result.is_ok();
    } else {
        ok = result.has_value();
    }
    if (!ok) {
        return Wrapped(result::in_place_err,
                       into_diagnostic(std::forward<R>(result).error()).wrap_err_with(std::forward<F>(message)));
    }
    if constexpr (std::is_void_v<typename Wrapped::value_type>) {
        return Wrapped(result::in_place_ok);
    } else {
        return Wrapped(result::in_place_ok, *std::forward<R>(result));
    }
}

/**
 * @brief Adds a message to the error of a result: Rust's `result.wrap_err("...")`.
 *
 * @code
 * return miette::wrap_err(parse(text), "failed to parse the manifest");
 * @endcode
 *
 * A `Result` with a `Report` or a diagnostic also has it as a member, called `context`.
 *
 * @param result a `Result` or a `std::expected`; an error that isn't a report becomes one.
 * @param message what was being done.
 * @return the value, or the error wrapped as by `Report::wrap_err`.
 */
template <detail::fallible R>
[[nodiscard]] detail::wrapped_t<R> wrap_err(R&& result, std::string message) {
    return wrap_err_with(std::forward<R>(result), [&] { return std::move(message); });
}

/**
 * @brief Turns an empty optional into an error.
 *
 * @param optional a `std::optional` or a `result::Option`.
 * @param message a function that returns the message, called only for an empty optional.
 * @param location where; the caller's location by default.
 * @return the value, or a report with only the message.
 */
template <detail::maybe O, std::invocable F>
[[nodiscard]] detail::wrapped_t<O> wrap_err_with(O&& optional, F&& message,
                                                 std::source_location location = std::source_location::current()) {
    using Wrapped = detail::wrapped_t<O>;
    if (!optional.has_value()) {
        return Wrapped(result::in_place_err,
                       Report::msg(std::string(std::invoke(std::forward<F>(message))), location));
    }
    return Wrapped(result::in_place_ok, *std::forward<O>(optional));
}

/**
 * @brief Turns an empty optional into an error.
 *
 * @param optional a `std::optional` or a `result::Option`.
 * @param message what is missing.
 * @param location where; the caller's location by default.
 * @return the value, or a report with only the message.
 */
template <detail::maybe O>
[[nodiscard]] detail::wrapped_t<O> wrap_err(O&& optional, std::string message,
                                            std::source_location location = std::source_location::current()) {
    return wrap_err_with(std::forward<O>(optional), [&] { return std::move(message); }, location);
}

// --- exceptions ---------------------------------------------------------------------------------

#if defined(__cpp_exceptions)

/** @brief An exception that carries a `Report`: what `Report::throw_` throws. */
class MIETTE_EXPORT ReportException : public std::exception {
public:
    /** @param report the report to carry. */
    explicit ReportException(Report report);
    ReportException(const ReportException&) noexcept = default;
    ReportException& operator=(const ReportException&) noexcept = default;
    ~ReportException() override;

    /** @brief The report's messages on one line, outermost first. */
    [[nodiscard]] const char* what() const noexcept override;
    /** @brief The report. Copies of the exception share it. */
    [[nodiscard]] const Report& report() const noexcept MIETTE_LIFETIMEBOUND;

private:
    friend MIETTE_EXPORT Report current_exception_report();

    /** @brief What the copies share: an exception must be copyable, and a report isn't. */
    struct State {
        Report report;
        std::string what;
    };
    std::shared_ptr<State> state_;
};

/**
 * @brief The report of the exception that is being handled: only for use in a `catch` block.
 *
 * It has the exception's `what()`, and the code of a `std::system_error`. The report of a
 * `ReportException` comes back as it was. `downcast_ref<std::exception_ptr>()` gives the exception.
 */
MIETTE_EXPORT Report current_exception_report();

/**
 * @brief Calls a function and turns whatever it throws into a report.
 *
 * @code
 * miette::Result<Json> json = miette::try_call([&] { return Json::parse(text); });
 * @endcode
 *
 * @param f the function.
 * @param args its arguments.
 * @return what it returned, or the report of `current_exception_report()`.
 */
template <class F, class... Args>
    requires std::invocable<F, Args...>
[[nodiscard]] Result<std::invoke_result_t<F, Args...>> try_call(F&& f, Args&&... args) {
    using R = Result<std::invoke_result_t<F, Args...>>;
    try {
        if constexpr (std::is_void_v<std::invoke_result_t<F, Args...>>) {
            std::invoke(std::forward<F>(f), std::forward<Args>(args)...);
            return R(result::in_place_ok);
        } else {
            return R(result::in_place_ok, std::invoke(std::forward<F>(f), std::forward<Args>(args)...));
        }
    } catch (...) {
        return R(result::in_place_err, current_exception_report());
    }
}

#endif

} // namespace miette
