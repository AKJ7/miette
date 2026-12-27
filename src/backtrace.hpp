/**
 * @file backtrace.hpp
 * @brief Writes backtraces. Not API.
 */
#pragma once

#include <string>

#include <miette/report_handler.hpp>

#include "term/terminal.hpp"

namespace miette::detail {

/** @brief What `backtrace_style` is for an environment. */
[[nodiscard]] BacktraceStyle backtrace_style_of(const term::Environment& environment);

/** @brief Appends a backtrace, innermost function first, or nothing when no function is left to show. */
void append_backtrace(std::string& out, const Backtrace& backtrace, BacktraceStyle style);

} // namespace miette::detail
