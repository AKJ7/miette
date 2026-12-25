/**
 * @file error.cpp
 * @brief `MietteError`. Its texts, codes and URLs are Rust miette's, so a report of one looks the
 * same.
 */
#include <miette/error.hpp>

namespace miette {

// --- creating -----------------------------------------------------------------------------------

MietteError MietteError::io(std::string message) { return {MietteErrorKind::Io, std::move(message)}; }

MietteError MietteError::io(std::error_code error) { return {MietteErrorKind::Io, error.message()}; }

MietteError MietteError::out_of_bounds() {
    return {MietteErrorKind::OutOfBounds, "The given offset is outside the bounds of its Source"};
}

// --- the parts of a diagnostic ------------------------------------------------------------------

std::string_view MietteError::code() const noexcept {
    return kind_ == MietteErrorKind::Io ? "miette::io_error" : "miette::span_out_of_bounds";
}

std::optional<std::string_view> MietteError::help() const noexcept {
    if (kind_ == MietteErrorKind::Io) {
        return std::nullopt; // the system's message is all there is to say
    }
    return "Double-check your spans. Do you have an off-by-one error?";
}

std::string_view MietteError::url() const noexcept {
    return kind_ == MietteErrorKind::Io
               ? "https://docs.rs/miette/7.6.0/miette/enum.MietteError.html#variant.IoError"
               : "https://docs.rs/miette/7.6.0/miette/enum.MietteError.html#variant.OutOfBounds";
}

} // namespace miette
