/**
 * @file error.hpp
 * @brief `MietteError`: what reading source code can fail with.
 */
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <miette/export.hpp>

#include "detail/config.hpp"

namespace miette {

/** @brief What went wrong in a `MietteError`. */
enum class MietteErrorKind {
    Io,          ///< The source couldn't be read.
    OutOfBounds, ///< A span isn't inside its source.
};

/** @brief The error of `SourceCode::read_span` and the library's other operations. It is a diagnostic. */
class MietteError {
public:
    // --- creating -------------------------------------------------------------------------------

    /**
     * @brief An error while reading a source.
     *
     * @param message what went wrong.
     * @return an error of the kind `Io`.
     */
    [[nodiscard]] MIETTE_EXPORT static MietteError io(std::string message);
    /**
     * @brief An error while reading a source.
     *
     * @param error the system's error; its message is this error's message.
     * @return an error of the kind `Io`.
     */
    [[nodiscard]] MIETTE_EXPORT static MietteError io(std::error_code error);
    /** @brief A span that isn't inside its source. */
    [[nodiscard]] MIETTE_EXPORT static MietteError out_of_bounds();

    // --- reading --------------------------------------------------------------------------------

    /** @brief The kind of error. */
    [[nodiscard]] MietteErrorKind kind() const noexcept { return kind_; }

    /** @brief What went wrong. */
    [[nodiscard]] const std::string& message() const noexcept MIETTE_LIFETIMEBOUND { return message_; }
    /** @brief `miette::io_error` or `miette::span_out_of_bounds`. */
    [[nodiscard]] MIETTE_EXPORT std::string_view code() const noexcept;
    /** @brief Advice, for a span out of bounds. */
    [[nodiscard]] MIETTE_EXPORT std::optional<std::string_view> help() const noexcept;
    /** @brief The documentation of the error in Rust's miette. */
    [[nodiscard]] MIETTE_EXPORT std::string_view url() const noexcept;

    /** @brief Whether the kind and the message are the same. */
    friend bool operator==(const MietteError&, const MietteError&) = default;

private:
    MietteError(MietteErrorKind kind, std::string message) : kind_(kind), message_(std::move(message)) {}

    MietteErrorKind kind_; ///< Decides `code()`, `help()` and `url()`.
    std::string message_;
};

} // namespace miette
