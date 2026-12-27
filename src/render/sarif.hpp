/**
 * @file sarif.hpp
 * @brief Writing diagnostics as SARIF. Not API: see `Format::Sarif`.
 */
#pragma once

#include <span>
#include <string>
#include <string_view>

#include <miette/report.hpp>

namespace miette::rendering {

/**
 * @brief The SARIF 2.1.0 document of a run.
 *
 * @param tool the name of the program.
 * @param version its version, or an empty text for none.
 * @param reports the diagnostics.
 * @return one JSON object, without a line end.
 */
[[nodiscard]] std::string sarif_document(std::string_view tool, std::string_view version,
                                         std::span<const Report* const> reports);

} // namespace miette::rendering
