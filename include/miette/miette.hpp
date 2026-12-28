/**
 * @file miette.hpp
 * @brief Rust's `miette` for C++20: diagnostics with source code, labels, help and codes.
 *
 * @code
 * #include <miette/miette.hpp>
 *
 * struct BadVersion {
 *     static constexpr std::string_view code = "cx::manifest::bad_version";
 *     static constexpr std::string_view help = "quote it: version = \"1.0\"";
 *
 *     miette::NamedSource src;
 *     miette::Label<"this is a number"> span;
 *     std::vector<miette::LabeledSpan> labels() const { return {span}; }
 *
 *     std::string message() const { return "the version must be a string"; }
 * };
 *
 * miette::Result<Manifest> parse(const std::string& text) {
 *     if (...) return miette::Err(BadVersion{miette::NamedSource("cx.toml", text), {34, 3}});
 *     ...
 * }
 * @endcode
 *
 * This header has everything; the others in this directory are its parts.
 */
#pragma once

#include "debug.hpp"
#include "diagnostic.hpp"
#include "error.hpp"
#include "fix.hpp"
#include "format.hpp"
#include "graphical.hpp"
#include "handler.hpp"
#include "highlighter.hpp"
#include "interop.hpp"
#include "json.hpp"
#include "labeled_span.hpp"
#include "miette_diagnostic.hpp"
#include "narratable.hpp"
#include "report.hpp"
#include "report_handler.hpp"
#include "source_code.hpp"
#include "source_span.hpp"
#include "termination.hpp"
#include "theme.hpp"
#include "word_wrap.hpp"
