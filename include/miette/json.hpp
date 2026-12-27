/**
 * @file json.hpp
 * @brief `JsonReportHandler`, which writes a diagnostic as JSON, for editors and other tools.
 */
#pragma once

#include <string>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "report_handler.hpp"

namespace miette {

/**
 * @brief Writes a diagnostic as one JSON object, on one line and without a line end.
 *
 * The keys are those of Rust's miette, in its order: `message`, `code`, `severity`, `causes`, `url`, `help`,
 * `filename`, `labels` and `related`. `code`, `url` and `help` are left out when the diagnostic has none, and
 * `filename` when there is no source code. The spans of labels are in bytes.
 *
 * Two keys are additions, and only there when they are needed: `fixes`, with the `Fix`es; and the `filename` of a label that
 * isn't in the diagnostic's source.
 */
class MIETTE_EXPORT JsonReportHandler final : public ReportHandler {
public:
    /** @brief A handler; there are no options. */
    JsonReportHandler() = default;

    /**
     * @brief Writes a diagnostic as JSON. It never fails, and the output is always valid JSON.
     *
     * @param out the JSON is appended to it.
     * @param diagnostic the diagnostic, or a `Report`.
     */
    void render_report(std::string& out, DiagnosticRef diagnostic) const;

    /** @brief The same as `render_report`. */
    void debug(DiagnosticRef diagnostic, std::string& out) const override;
};

/** @brief `JsonReportHandler`, by its name in Rust. */
using JSONReportHandler = JsonReportHandler;

} // namespace miette
