/**
 * @file labeled_span.hpp
 * @brief `LabeledSpan`, a span with a note, and `Label`, a span whose note is part of its type.
 */
#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "detail/config.hpp"
#include "source_code.hpp"
#include "source_span.hpp"

namespace miette {

/**
 * @brief A part of the source to underline, with an optional text next to it.
 *
 * One label of a diagnostic can be primary: its position is the one shown for the whole snippet.
 * Without a primary label, the first one's is.
 *
 * A label is in the source code of its diagnostic, unless `in` puts it into another.
 */
class LabeledSpan {
public:
    // --- construction ---------------------------------------------------------------------------

    /**
     * @param label the text, or `std::nullopt` to only underline.
     * @param offset the first byte.
     * @param len the number of bytes.
     */
    LabeledSpan(std::optional<std::string> label, std::size_t offset, std::size_t len) noexcept
        : label_(std::move(label)), span_(offset, len) {}

    /**
     * @brief A label for a span.
     *
     * @param label the text, or `std::nullopt` to only underline.
     * @param span the part of the source.
     * @return the label, not primary.
     */
    [[nodiscard]] static LabeledSpan new_with_span(std::optional<std::string> label, SourceSpan span) noexcept {
        return {std::move(label), span.offset(), span.len()};
    }

    /**
     * @brief Like `new_with_span`, for the primary label.
     *
     * @param label the text, or `std::nullopt` to only underline.
     * @param span the part of the source.
     * @return the label, primary.
     */
    [[nodiscard]] static LabeledSpan new_primary_with_span(std::optional<std::string> label, SourceSpan span) noexcept {
        return new_with_span(std::move(label), span).set_primary(true);
    }

    /**
     * @brief A label with a text: the common case.
     *
     * @param span the part of the source.
     * @param label the text.
     * @return the label.
     */
    [[nodiscard]] static LabeledSpan at(SourceSpan span, std::string label) noexcept {
        return new_with_span(std::move(label), span);
    }

    /**
     * @brief A label that points between two characters.
     *
     * @param offset the byte it points before; the source's size for its end.
     * @param label the text.
     * @return the label, with an empty span.
     */
    [[nodiscard]] static LabeledSpan at_offset(std::size_t offset, std::string label) noexcept {
        return {std::move(label), offset, 0};
    }

    /**
     * @brief A label without text.
     *
     * @param span the part of the source.
     * @return the label.
     */
    [[nodiscard]] static LabeledSpan underline(SourceSpan span) noexcept { return new_with_span(std::nullopt, span); }

    // --- reading --------------------------------------------------------------------------------

    /** @brief The text, if there is one. */
    [[nodiscard]] const std::optional<std::string>& label() const noexcept MIETTE_LIFETIMEBOUND { return label_; }
    /** @brief The part of the source. */
    [[nodiscard]] const SourceSpan& inner() const noexcept MIETTE_LIFETIMEBOUND { return span_; }
    /** @brief The offset of the first byte. */
    [[nodiscard]] std::size_t offset() const noexcept { return span_.offset(); }
    /** @brief The number of bytes. */
    [[nodiscard]] std::size_t len() const noexcept { return span_.len(); }
    /** @brief Whether the span has no bytes. */
    [[nodiscard]] bool is_empty() const noexcept { return span_.is_empty(); }
    /** @brief Whether this is the primary label. */
    [[nodiscard]] bool primary() const noexcept { return primary_; }

    // --- changing -------------------------------------------------------------------------------

    /**
     * @brief Changes the text.
     *
     * @param label the new text, or `std::nullopt` to only underline.
     */
    void set_label(std::optional<std::string> label) noexcept { label_ = std::move(label); }

    /**
     * @brief Makes this the primary label, or not.
     *
     * @param primary whether it is.
     * @return the changed label.
     */
    [[nodiscard]] LabeledSpan set_primary(bool primary) && noexcept {
        primary_ = primary;
        return std::move(*this);
    }

    // --- another source -------------------------------------------------------------------------

    /**
     * @brief Puts the label in a source of its own, for a diagnostic about several files. Rust's miette can't do that.
     *
     * @code
     * miette::LabeledSpan::at(declaration, "declared here").in(header)
     * @endcode
     *
     * @param source any `SourceCode`, or text (see `TextSource` for who owns it). Labels in copies of a `NamedSource` or a
     * `TextSource` are in the same source; for a `SourceCode` of your own, share it with a `std::shared_ptr`.
     * @return the changed label.
     */
    template <::miette::source_code S>
    [[nodiscard]] LabeledSpan in(S&& source) && {
        source_ = detail::share_source(std::forward<S>(source));
        return std::move(*this);
    }

    /** @brief The source given to `in`, or null when the label is in the diagnostic's. */
    [[nodiscard]] const SourceCode* source_code() const noexcept MIETTE_LIFETIMEBOUND { return source_.get(); }

    /** @brief Whether the text, the span, `primary()` and the source are the same. */
    friend bool operator==(const LabeledSpan& a, const LabeledSpan& b) noexcept {
        return a.label_ == b.label_ && a.span_ == b.span_ && a.primary_ == b.primary_ &&
               (a.source_ == b.source_ ||
                (a.source_ != nullptr && b.source_ != nullptr && a.source_->identity() == b.source_->identity()));
    }

private:
    std::optional<std::string> label_;
    SourceSpan span_;
    bool primary_ = false;
    std::shared_ptr<const SourceCode> source_; ///< Null for the diagnostic's.
};

namespace detail {

/** @brief A string literal as a template argument. */
template <std::size_t N>
struct FixedString {
    char text[N]{}; // NOLINT(*-avoid-c-arrays): deduced from a literal

    /** @param literal the string literal. */
    consteval FixedString(const char (&literal)[N]) { std::copy_n(literal, N, text); } // NOLINT(*-avoid-c-arrays)

    /** @brief The text, without the literal's final null character. */
    [[nodiscard]] constexpr std::string_view view() const noexcept { return {text, N - 1}; }
};

} // namespace detail

/**
 * @brief A `SourceSpan` whose label is part of its type, for members of diagnostic types.
 *
 * It is made and used like a `SourceSpan`, and converts to a `LabeledSpan`. `Label<>` underlines
 * without a text. So `labels()` can return `{span}`.
 *
 * @tparam Text the label's text, a string literal.
 */
template <detail::FixedString Text = "">
class Label : public SourceSpan {
public:
    using SourceSpan::SourceSpan;

    /** @brief The empty span at the beginning of the source. */
    constexpr Label() noexcept = default;
    /** @param span the part of the source. */
    constexpr Label(SourceSpan span) noexcept : SourceSpan(span) {}

    /** @brief The text; empty for `Label<>`. */
    [[nodiscard]] static constexpr std::string_view text() noexcept { return Text.view(); }

    /** @brief The span and its text. */
    operator LabeledSpan() const {
        if constexpr (Text.view().empty()) {
            return LabeledSpan::underline(*this);
        } else {
            return LabeledSpan::at(*this, std::string(text()));
        }
    }
};

} // namespace miette

/** @cond MIETTE_STD_SPECIALIZATIONS */

/** @brief Hashes a `LabeledSpan`. */
template <>
struct std::hash<miette::LabeledSpan> {
    /** @brief The hash of the text, the span, `primary()` and the source. */
    std::size_t operator()(const miette::LabeledSpan& label) const noexcept {
        const std::size_t seed = miette::detail::hash_combine(std::hash<std::optional<std::string>>{}(label.label()),
                                                              std::hash<miette::SourceSpan>{}(label.inner()));
        const std::size_t source =
            label.source_code() != nullptr ? std::hash<const void*>{}(label.source_code()->identity().text) : 0;
        return miette::detail::hash_combine(miette::detail::hash_combine(seed, label.primary() ? 1 : 0), source);
    }
};

/** @endcond */
