/**
 * @file fix.hpp
 * @brief `Fix`, a change to the source code that solves the problem, and `apply_fixes`.
 *
 * Rust's miette has nothing like it. A diagnostic offers fixes with a function `fixes()`.
 */
#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/export.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "source_span.hpp"

namespace miette {

/** @brief One change of a `Fix`: new text for a part of the source. */
class FixEdit {
public:
    /**
     * @param span what to replace; an empty span only inserts.
     * @param replacement the new text; an empty one only removes.
     */
    FixEdit(SourceSpan span, std::string replacement) noexcept : span_(span), replacement_(std::move(replacement)) {}

    /** @brief What is replaced. */
    [[nodiscard]] const SourceSpan& span() const noexcept MIETTE_LIFETIMEBOUND { return span_; }
    /** @brief The new text. */
    [[nodiscard]] const std::string& replacement() const noexcept MIETTE_LIFETIMEBOUND { return replacement_; }

    /** @brief Whether both change the same part to the same text. */
    friend bool operator==(const FixEdit&, const FixEdit&) = default;

private:
    SourceSpan span_;
    std::string replacement_;
};

/**
 * @brief A change to the source code of a diagnostic that solves the problem.
 *
 * @code
 * std::vector<miette::Fix> fixes() const {
 *     return {miette::Fix("use `standard`").replace(span, "standard")};
 * }
 * @endcode
 *
 * It has one or more edits, which belong together: all of them are made, or none. They are in the diagnostic's own
 * source code, with the offsets of the unchanged text. Several fixes of one diagnostic are for several problems, and not
 * a choice.
 */
class MIETTE_EXPORT Fix {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @param message what the fix does, such as "use `standard`". */
    explicit Fix(std::string message) noexcept;

    /**
     * @brief Replaces a part of the source.
     *
     * @param span the part.
     * @param replacement its new text.
     * @return the changed fix.
     */
    [[nodiscard]] Fix replace(SourceSpan span, std::string replacement) &&;
    /**
     * @brief Inserts text. Several insertions at the same place stay in the order they are added.
     *
     * @param offset the byte it goes before; the source's size for its end.
     * @param text the text.
     * @return the changed fix.
     */
    [[nodiscard]] Fix insert(std::size_t offset, std::string text) &&;
    /**
     * @brief Removes a part of the source.
     *
     * @param span the part; with its line end, to remove a whole line.
     * @return the changed fix.
     */
    [[nodiscard]] Fix remove(SourceSpan span) &&;
    /**
     * @brief Says that the fix is a guess, which a person has to look at. It is shown as one, and not applied by default.
     *
     * @return the changed fix.
     */
    [[nodiscard]] Fix maybe_incorrect() && noexcept;

    // --- reading --------------------------------------------------------------------------------

    /** @brief What the fix does. */
    [[nodiscard]] const std::string& message() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The edits, in the order they were added. */
    [[nodiscard]] const std::vector<FixEdit>& edits() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief Whether the fix can be applied without asking: not `maybe_incorrect()`. */
    [[nodiscard]] bool is_certain() const noexcept;

    /** @brief Whether every part is the same. */
    friend bool operator==(const Fix&, const Fix&) = default;

private:
    std::string message_;
    std::vector<FixEdit> edits_;
    bool certain_ = true;
};

// --- applying fixes -----------------------------------------------------------------------------

/** @brief Which fixes to apply. */
enum class FixLevel {
    Certain, ///< Only those that aren't `maybe_incorrect()`; the others are left out.
    All,     ///< All of them.
};

/** @brief What is wrong with a fix. */
enum class FixErrorKind {
    OutOfBounds, ///< An edit isn't inside the source.
    Overlap,     ///< Two edits change the same place.
};

/** @brief The error of `apply_fixes`. It is a diagnostic. */
class MIETTE_EXPORT FixError {
public:
    /**
     * @param kind what is wrong.
     * @param fix the message of the fix that can't be applied.
     */
    FixError(FixErrorKind kind, std::string fix) noexcept;

    /** @brief What is wrong. */
    [[nodiscard]] FixErrorKind kind() const noexcept;
    /** @brief The message of the fix that can't be applied. */
    [[nodiscard]] const std::string& fix() const noexcept MIETTE_LIFETIMEBOUND;

    /** @brief What went wrong, with the message of the fix. */
    [[nodiscard]] std::string message() const;
    /** @brief `miette::fix_out_of_bounds` or `miette::fixes_overlap`. */
    [[nodiscard]] std::string_view code() const noexcept;

    /** @brief Whether the kind and the fix are the same. */
    friend bool operator==(const FixError&, const FixError&) = default;

private:
    FixErrorKind kind_;
    std::string fix_;
};

/**
 * @brief Applies fixes to a text, all of them or none.
 *
 * Edits can touch, but not overlap; insertions of two fixes at the same place overlap too, since nothing says which comes
 * first. The order of the fixes doesn't matter.
 *
 * @param source the text the fixes are for, unchanged since.
 * @param fixes the fixes.
 * @param level which of them to apply.
 * @return the new text, or a `FixError` when an edit overlaps another or isn't inside the text.
 */
[[nodiscard]] MIETTE_EXPORT result::Result<std::string, FixError>
apply_fixes(std::string_view source, std::span<const Fix> fixes, FixLevel level = FixLevel::Certain);

/** @brief What `apply_compatible_fixes` returns. */
struct FixedText {
    std::string text;         ///< The new text.
    std::size_t applied = 0;  ///< How many fixes are in it.
    std::vector<Fix> skipped; ///< Those that overlap one before them, or aren't inside the text.
};

/**
 * @brief Applies the fixes of many diagnostics to a text, as an option `--fix` does.
 *
 * A fix that can't be applied together with the ones before it is skipped as a whole. After checking the new text again,
 * the program can apply what was skipped.
 *
 * @param source the text the fixes are for, unchanged since.
 * @param fixes the fixes; the earlier of two that overlap is applied.
 * @param level which of them to apply. Those left out by it don't count as skipped.
 * @return the new text, and what was skipped.
 */
[[nodiscard]] MIETTE_EXPORT FixedText apply_compatible_fixes(std::string_view source, std::span<const Fix> fixes,
                                                             FixLevel level = FixLevel::Certain);

} // namespace miette
