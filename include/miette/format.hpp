/**
 * @file format.hpp
 * @brief Printing reports: `render`, `eprint`, `std::format` and streams.
 *
 * | Expression                       | Text                                        |
 * | -------------------------------- | ------------------------------------------- |
 * | `std::format("{}", report)`      | the message                                 |
 * | `std::format("{:#}", report)`    | everything, as the report's handler does it |
 * | `std::format("{:?}", report)`    | the same                                    |
 * | `std::cout << report`            | the message                                 |
 * | `miette::render(report)`         | everything                                  |
 * | `miette::eprint(report)`         | everything, to standard error               |
 *
 * `render` and `eprint` take any diagnostic. The others take a `Report` or a `DiagnosticRef`: write
 * `std::format("{:#}", miette::DiagnosticRef(bad_version))` for a diagnostic of your own.
 */
#pragma once

#include <algorithm>
#include <concepts>
#include <format>
#include <ostream>
#include <string>

#include <miette/export.hpp>
#include <result/error.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "report.hpp"

namespace miette {

namespace detail {

// What the functions below do for a report. They aren't overloads: every diagnostic converts to a report too.

/** @brief `render`. */
[[nodiscard]] MIETTE_EXPORT std::string render_report(const Report& report);
/** @brief The message, as the report's handler writes it. */
[[nodiscard]] MIETTE_EXPORT std::string display_report(const Report& report);
/** @brief Writes a text to standard error. */
MIETTE_EXPORT void write_to_stderr(const std::string& text);

/** @brief What has a formatter. */
template <class T>
concept printable = std::same_as<T, Report> || std::same_as<T, DiagnosticRef>;

/** @brief The message. */
template <printable T>
[[nodiscard]] std::string display(const T& report) {
    if constexpr (std::same_as<T, Report>) {
        return display_report(report);
    } else {
        return report.message();
    }
}

} // namespace detail

/** @brief Everything about a report, as its handler writes it. */
template <std::same_as<Report> R>
[[nodiscard]] std::string render(const R& report) {
    return detail::render_report(report);
}
/** @brief Everything about a diagnostic, as the handler of a report of it would write it. */
[[nodiscard]] MIETTE_EXPORT std::string render(DiagnosticRef diagnostic);

/**
 * @brief Writes everything about a report to standard error.
 *
 * On Windows this is the way to print one: it makes the console show UTF-8 and colors.
 *
 * @param report the report.
 */
template <std::same_as<Report> R>
void eprint(const R& report) {
    detail::write_to_stderr(render(report));
}
/**
 * @brief Writes everything about a diagnostic to standard error.
 *
 * @param diagnostic the diagnostic.
 */
MIETTE_EXPORT void eprint(DiagnosticRef diagnostic);

/** @brief Writes the message. */
template <detail::printable T>
std::ostream& operator<<(std::ostream& out, const T& report) {
    return out << detail::display(report);
}

} // namespace miette

/** @cond MIETTE_STD_SPECIALIZATIONS */

// Not for every diagnostic: `result` takes what has a formatter for a plain text, and its `context` would then
// drop the code and the labels.

/** @brief Formats a `Report` or a `DiagnosticRef`: `{}` is the message, `{:#}` and `{:?}` everything. */
template <miette::detail::printable T>
struct std::formatter<T, char> {
    /** @brief Reads the spec: empty, `#` or `?`. */
    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && (*it == '#' || *it == '?')) {
            everything_ = true;
            ++it;
        }
#if defined(__cpp_exceptions)
        if (it != ctx.end() && *it != '}') {
            throw std::format_error("a report's format spec is empty, `#` or `?`");
        }
#endif
        return it;
    }

    /** @brief Writes the report. */
    template <class Context>
    auto format(const T& report, Context& ctx) const {
        const std::string text = everything_ ? miette::render(report) : miette::detail::display(report);
        return std::copy(text.begin(), text.end(), ctx.out());
    }

private:
    bool everything_ = false;
};

/** @endcond */

/** @cond MIETTE_INTERNAL */

/** @brief Having a formatter doesn't make a report a plain text: `RESULT_TRY` mustn't drop its other parts. */
template <class Kind>
struct result::error_from<result::BasicError<Kind>, miette::Report> {};
/** @copydoc error_from<result::BasicError<Kind>,miette::Report> */
template <class Kind>
struct result::error_from<result::BasicError<Kind>, miette::DiagnosticRef> {};

/** @endcond */
