/**
 * @file source_span.hpp
 * @brief Positions in source code: `SourceOffset` and `SourceSpan`, both in bytes.
 */
#pragma once

#include <compare>
#include <cstddef>
#include <functional>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>

#include <miette/export.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"

namespace miette {

class MietteError;

/** @brief A byte offset from the beginning of a source. */
class SourceOffset {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @brief Offset 0. */
    constexpr SourceOffset() noexcept = default;
    /** @param offset the offset in bytes. */
    constexpr SourceOffset(std::size_t offset) noexcept : offset_(offset) {}

    // --- reading --------------------------------------------------------------------------------

    /** @brief The offset in bytes. */
    [[nodiscard]] constexpr std::size_t offset() const noexcept { return offset_; }

    // --- from a line and a column ---------------------------------------------------------------

    /**
     * @brief The offset of a line and column, as editors and parsers report them.
     *
     * @param source the text, in UTF-8.
     * @param line the line, from 1. Lines end in `\n`.
     * @param column the column, from 1, in characters (code points, not bytes).
     * @return the offset. A column past the end of its line continues in the lines after it, and a
     * position past the end of the text gives the text's size.
     */
    [[nodiscard]] MIETTE_EXPORT static SourceOffset from_location(std::string_view source, std::size_t line,
                                                                  std::size_t column) noexcept;

    /**
     * @brief The place this function is called from, in its own source file.
     *
     * A debugging aid: it reads the file the program was compiled from, which may not exist where
     * the program runs.
     *
     * @param location the place; the caller's by default.
     * @return the file's name and the offset in it, or the error of reading the file.
     */
    [[nodiscard]] MIETTE_EXPORT static result::Result<std::pair<std::string, SourceOffset>, MietteError>
    from_current_location(std::source_location location = std::source_location::current());

    /** @brief Compares the offsets. */
    friend constexpr auto operator<=>(const SourceOffset&, const SourceOffset&) noexcept = default;

private:
    std::size_t offset_ = 0;
};

/** @brief A range of bytes in a source: where it starts and how long it is. */
class SourceSpan {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @brief The empty span at the beginning of the source. */
    constexpr SourceSpan() noexcept = default;

    /**
     * @param start the first byte.
     * @param length the number of bytes.
     */
    constexpr SourceSpan(SourceOffset start, std::size_t length) noexcept : start_(start), length_(length) {}
    /** @copydoc SourceSpan(SourceOffset,std::size_t) */
    constexpr SourceSpan(std::size_t start, std::size_t length) noexcept : start_(start), length_(length) {}

    /** @param start_len the first byte and the number of bytes. */
    constexpr SourceSpan(std::pair<std::size_t, std::size_t> start_len) noexcept
        : start_(start_len.first), length_(start_len.second) {}

    /** @param point where the empty span is. */
    constexpr SourceSpan(SourceOffset point) noexcept : start_(point) {}
    /** @copydoc SourceSpan(SourceOffset) */
    constexpr SourceSpan(std::size_t point) noexcept : start_(point) {}

    /**
     * @brief The span of the bytes `begin` to `end`, without `end`: Rust's `begin..end`.
     *
     * @param begin the first byte.
     * @param end one past the last byte.
     * @return the span; empty when `end` isn't after `begin`.
     */
    [[nodiscard]] static constexpr SourceSpan range(std::size_t begin, std::size_t end) noexcept {
        return {begin, end > begin ? end - begin : 0};
    }

    // --- reading --------------------------------------------------------------------------------

    /** @brief The offset of the first byte. */
    [[nodiscard]] constexpr std::size_t offset() const noexcept { return start_.offset(); }
    /** @brief The number of bytes. */
    [[nodiscard]] constexpr std::size_t len() const noexcept { return length_; }
    /** @brief Whether the span has no bytes; it then points between two characters. */
    [[nodiscard]] constexpr bool is_empty() const noexcept { return length_ == 0; }

    /** @brief Compares the offsets, then the lengths. */
    friend constexpr auto operator<=>(const SourceSpan&, const SourceSpan&) noexcept = default;

private:
    SourceOffset start_;
    std::size_t length_ = 0;
};

namespace detail {

/**
 * @brief Mixes a hash into another.
 *
 * @param seed the hash so far.
 * @param value the hash to add.
 * @return the combined hash; the order of the calls matters.
 */
constexpr std::size_t hash_combine(std::size_t seed, std::size_t value) noexcept {
    return seed ^ (value + 0x9e3779b9U + (seed << 6U) + (seed >> 2U));
}

} // namespace detail
} // namespace miette

/** @cond MIETTE_STD_SPECIALIZATIONS */

/** @brief Hashes a `SourceOffset`. */
template <>
struct std::hash<miette::SourceOffset> {
    /** @brief The hash of the offset. */
    std::size_t operator()(const miette::SourceOffset& offset) const noexcept {
        return std::hash<std::size_t>{}(offset.offset());
    }
};

/** @brief Hashes a `SourceSpan`. */
template <>
struct std::hash<miette::SourceSpan> {
    /** @brief The hash of the offset and the length. */
    std::size_t operator()(const miette::SourceSpan& span) const noexcept {
        return miette::detail::hash_combine(std::hash<std::size_t>{}(span.offset()), std::hash<std::size_t>{}(span.len()));
    }
};

/** @endcond */
