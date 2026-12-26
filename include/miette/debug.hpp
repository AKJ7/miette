/**
 * @file debug.hpp
 * @brief `DebugReportHandler`, which lists the parts of a diagnostic on one line.
 */
#pragma once

#include <string>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "report_handler.hpp"

namespace miette {

/**
 * @brief Writes the parts of a diagnostic on one line, as Rust prints a struct for debugging: for logs and tests.
 *
 * Only the message, code, severity, URL, help, labels and `diagnostic_source()` are written, as in Rust.
 */
class MIETTE_EXPORT DebugReportHandler final : public ReportHandler {
public:
    /** @brief A handler; there are no options. */
    DebugReportHandler() = default;

    /**
     * @brief Lists the parts of a diagnostic.
     *
     * @param out the line is appended to it, with a line end.
     * @param diagnostic the diagnostic, or a `Report`.
     */
    void render_report(std::string& out, DiagnosticRef diagnostic) const;

    /** @brief The same as `render_report`. */
    void debug(DiagnosticRef diagnostic, std::string& out) const override;
};

} // namespace miette
