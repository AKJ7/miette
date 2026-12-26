/**
 * @file narratable.hpp
 * @brief `NarratableReportHandler`, which describes a diagnostic in words, for screen readers.
 */
#pragma once

#include <cstddef>
#include <optional>
#include <string>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "report_handler.hpp"

namespace miette {

/**
 * @brief Writes a diagnostic as plain sentences, without drawings, colors or wrapped lines: for screen
 * readers and braille displays.
 *
 * The wording is that of Rust's miette. `MietteHandler` uses it when the environment variable `NO_GRAPHICS`
 * is set.
 */
class MIETTE_EXPORT NarratableReportHandler final : public ReportHandler {
public:
    /** @brief A handler with the default options. */
    NarratableReportHandler() = default;

    /** @brief Names the causes of a diagnostic. The default. */
    [[nodiscard]] NarratableReportHandler with_cause_chain() &&;
    /** @brief Leaves out the causes of a diagnostic; those of related diagnostics are still named. */
    [[nodiscard]] NarratableReportHandler without_cause_chain() &&;
    /**
     * @brief Sets a text to put under every report.
     *
     * @param footer the text; none by default.
     * @return the changed handler.
     */
    [[nodiscard]] NarratableReportHandler with_footer(std::string footer) &&;
    /**
     * @brief Sets how much source code is read out around the labels.
     *
     * @param lines the lines before and after; 1 by default.
     * @return the changed handler.
     */
    [[nodiscard]] NarratableReportHandler with_context_lines(std::size_t lines) &&;

    /**
     * @brief Describes a diagnostic. It never fails.
     *
     * @param out the text is appended to it, in UTF-8.
     * @param diagnostic the diagnostic, or a `Report`.
     */
    void render_report(std::string& out, DiagnosticRef diagnostic) const;

    /** @brief The same as `render_report`. */
    void debug(DiagnosticRef diagnostic, std::string& out) const override;

private:
    std::optional<std::string> footer_;
    std::size_t context_lines_ = 1;
    bool cause_chain_ = true;
};

} // namespace miette
