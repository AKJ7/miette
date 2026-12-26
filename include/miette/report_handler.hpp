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

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <miette/export.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"

namespace miette {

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

} // namespace detail
} // namespace miette
