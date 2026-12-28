/**
 * @file source_code.hpp
 * @brief The text diagnostics point into: `SourceCode`, `SpanContents`, `TextSource` and
 * `NamedSource`.
 */
#pragma once

#include <atomic>
#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <miette/export.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "error.hpp"
#include "source_span.hpp"

namespace miette {

/**
 * @brief The part of a source that `SourceCode::read_span` returns: the lines of a span and its
 * context, and where they are.
 *
 * It may refer to the source it came from, so it must not outlive it.
 */
class MIETTE_EXPORT SpanContents {
public:
    virtual ~SpanContents();

    /** @brief The bytes: the span and the lines around it. Valid while this object is. */
    [[nodiscard]] virtual std::string_view data() const = 0;
    /** @brief Where `data()` is in the source. */
    [[nodiscard]] virtual SourceSpan span() const = 0;
    /** @brief The name of the source (of a file, say), if it has one. */
    [[nodiscard]] virtual std::optional<std::string_view> name() const;
    /** @brief The line `data()` starts in, from 0. */
    [[nodiscard]] virtual std::size_t line() const = 0;
    /** @brief The column in `line()` that `data()` starts at, from 0, in bytes. */
    [[nodiscard]] virtual std::size_t column() const = 0;
    /** @brief The number of line ends read from the start of the source to the end of `data()`. */
    [[nodiscard]] virtual std::size_t line_count() const = 0;
    /** @brief The language of the source, such as `C++` or `TOML`, for syntax highlighting. */
    [[nodiscard]] virtual std::optional<std::string_view> language() const;

protected:
    SpanContents() = default;
    SpanContents(const SpanContents&) = default;
    SpanContents(SpanContents&&) = default;
    SpanContents& operator=(const SpanContents&) = default;
    SpanContents& operator=(SpanContents&&) = default;
};

/** @brief A ready-made `SpanContents`, for implementations of `SourceCode`. */
class MIETTE_EXPORT MietteSpanContents final : public SpanContents {
public:
    /**
     * @param data the bytes, kept as a reference.
     * @param span where they are in the source.
     * @param line the line they start in, from 0.
     * @param column the column they start at, from 0.
     * @param line_count the number of line ends up to their end.
     */
    MietteSpanContents(std::string_view data, SourceSpan span, std::size_t line, std::size_t column,
                       std::size_t line_count) noexcept;

    /**
     * @brief Contents of a source with a name.
     *
     * @param name the source's name.
     * @param data the bytes, kept as a reference.
     * @param span where they are in the source.
     * @param line the line they start in, from 0.
     * @param column the column they start at, from 0.
     * @param line_count the number of line ends up to their end.
     * @return the contents, without a language.
     */
    [[nodiscard]] static MietteSpanContents new_named(std::string name, std::string_view data, SourceSpan span,
                                                      std::size_t line, std::size_t column, std::size_t line_count);

    /**
     * @brief Sets the language.
     *
     * @param language its name, such as `C++` or `TOML`.
     * @return the changed contents.
     */
    [[nodiscard]] MietteSpanContents with_language(std::string language) &&;

    [[nodiscard]] std::string_view data() const override;
    [[nodiscard]] SourceSpan span() const override;
    [[nodiscard]] std::optional<std::string_view> name() const override;
    [[nodiscard]] std::size_t line() const override;
    [[nodiscard]] std::size_t column() const override;
    [[nodiscard]] std::size_t line_count() const override;
    [[nodiscard]] std::optional<std::string_view> language() const override;

private:
    std::string_view data_;
    SourceSpan span_;
    std::size_t line_;
    std::size_t column_;
    std::size_t line_count_;
    std::optional<std::string> name_;
    std::optional<std::string> language_;
};

/** @brief Which text a `SourceCode` is, to find the labels that are in the same one: see `SourceCode::identity`. */
struct SourceIdentity {
    const void* text = nullptr; ///< Where the text is, or the source itself.
    std::size_t size = 0;       ///< The size of the text, if it is known.
    std::string_view name{};    ///< The name of the source. Valid while the source is.

    /** @brief Whether it is the same text, by the same name. Equal texts in two places aren't the same. */
    friend bool operator==(const SourceIdentity&, const SourceIdentity&) = default;
};

/**
 * @brief Text that spans can be read from.
 *
 * `TextSource` implements it for text in memory. Implement it for anything else: a file read when
 * it is needed, or an editor's buffer.
 */
class MIETTE_EXPORT SourceCode {
public:
    virtual ~SourceCode();

    /**
     * @brief Reads a span and the lines around it.
     *
     * @param span the bytes to read.
     * @param context_lines_before how many lines to add before the span's first line. With 0, the
     * contents start at the span itself, not at the beginning of its line.
     * @param context_lines_after how many lines to add after the span's last line. With 0, the
     * contents end with the span.
     * @return the contents, valid while this source is; or `MietteErrorKind::OutOfBounds` when the
     * span isn't in the source, or `MietteErrorKind::Io` when the source can't be read.
     */
    [[nodiscard]] virtual result::Result<std::unique_ptr<SpanContents>, MietteError>
    read_span(const SourceSpan& span, std::size_t context_lines_before, std::size_t context_lines_after) const = 0;

    /**
     * @brief Which text this is. Labels in sources with the same identity are drawn together.
     *
     * By default, every object is a text of its own. Override it when copies of yours have the same text.
     */
    [[nodiscard]] virtual SourceIdentity identity() const noexcept;

protected:
    SourceCode() = default;
    SourceCode(const SourceCode&) = default;
    SourceCode(SourceCode&&) = default;
    SourceCode& operator=(const SourceCode&) = default;
    SourceCode& operator=(SourceCode&&) = default;
};

/** @cond MIETTE_INTERNAL */
namespace detail {

/** @brief Where the lines of a long text start, found when it is read so often that this pays. For all threads. */
class MIETTE_EXPORT LineIndex {
public:
    LineIndex() noexcept = default;
    /** @brief An empty index: the other one stays with its text. */
    LineIndex(const LineIndex& /*other*/) noexcept {}
    /** @brief Empties the index, for a new text. */
    LineIndex& operator=(const LineIndex& other) noexcept;
    ~LineIndex();

    /**
     * @brief The offsets where the lines start, or nothing as long as reading without them costs less.
     *
     * @param text the text, always the same; without `NDEBUG`, an assertion checks that.
     * @param cost the bytes that reading without the index would go through.
     */
    [[nodiscard]] std::span<const std::size_t> starts(std::string_view text, std::size_t cost) const;

private:
    struct Lines; ///< Only the library knows it, since it has more in it without `NDEBUG`.

    mutable std::atomic<const Lines*> lines_ = nullptr;
    mutable std::atomic<std::size_t> spent_ = 0; ///< The costs so far.
};

} // namespace detail
/** @endcond */

/**
 * @brief Source code in memory: owned, shared or borrowed text.
 *
 * Copies share the text, so they are cheap. Lines end in `\n`, `\r\n` or `\r`.
 *
 * As in Rust's miette, a span may reach one byte past the end of the text, so an error at the end
 * of the input can have a visible span.
 *
 * It remembers where the lines are once a long text was read a few times, so borrowed text mustn't change.
 * When the library is compiled without `NDEBUG`, an assertion fails if it did. For a changed text, make a new source.
 */
class MIETTE_EXPORT TextSource final : public SourceCode {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @param text the text, owned by the source. */
    TextSource(std::string text);
    /** @param text the text, owned by the source. */
    TextSource(std::vector<char> text);
    /** @param text the text, shared with its other owners. Null is an empty text. */
    TextSource(std::shared_ptr<const std::string> text) noexcept;
    /** @param text the text, borrowed: the caller keeps it alive. */
    TextSource(MIETTE_LIFETIMEBOUND std::string_view text) noexcept;
    /** @param text the text, borrowed: a string literal, or text the caller keeps alive. Null is an empty text. */
    TextSource(MIETTE_LIFETIMEBOUND const char* text) noexcept;

    // Without move operations, a moved-from source keeps its text instead of a dangling view.
    /** @brief Shares the other source's text. */
    TextSource(const TextSource&) = default;
    /** @brief Shares the other source's text. */
    TextSource& operator=(const TextSource&) = default;
    ~TextSource() override;

    // --- reading --------------------------------------------------------------------------------

    /** @brief The whole text. */
    [[nodiscard]] std::string_view text() const noexcept;

    [[nodiscard]] result::Result<std::unique_ptr<SpanContents>, MietteError>
    read_span(const SourceSpan& span, std::size_t context_lines_before,
              std::size_t context_lines_after) const override;
    /** @brief The text, which copies share. */
    [[nodiscard]] SourceIdentity identity() const noexcept override;

private:
    std::shared_ptr<const void> owner_; ///< Keeps the text alive; null when it is borrowed.
    std::string_view text_;
    detail::LineIndex lines_;
};

/**
 * @brief Satisfied by what can be used as source code: a `SourceCode`, a shared pointer to one, or
 * text that makes a `TextSource`.
 */
template <class S>
concept source_code =
    (std::derived_from<std::remove_cvref_t<S>, SourceCode> && std::constructible_from<std::remove_cvref_t<S>, S>) ||
    std::convertible_to<S, std::shared_ptr<const SourceCode>> || std::constructible_from<TextSource, S>;

namespace detail {

/**
 * @brief Moves or copies any `source_code` to where diagnostics can share it.
 *
 * @param source the source; a shared pointer is kept as it is, and a null one becomes an empty text.
 * @return the source, never null.
 */
template <source_code S>
[[nodiscard]] std::shared_ptr<const SourceCode> share_source(S&& source) {
    using Source = std::remove_cvref_t<S>;
    if constexpr (std::derived_from<Source, SourceCode>) {
        return std::make_shared<const Source>(std::forward<S>(source));
    } else if constexpr (std::convertible_to<S, std::shared_ptr<const SourceCode>>) {
        std::shared_ptr<const SourceCode> shared = std::forward<S>(source);
        return shared ? std::move(shared) : std::make_shared<const TextSource>(std::string_view());
    } else {
        return std::make_shared<const TextSource>(std::forward<S>(source));
    }
}

} // namespace detail

/**
 * @brief A source with a name, usually a file's, and optionally a language.
 *
 * @code
 * auto src = miette::NamedSource("cx.toml", text).with_language("toml");
 * @endcode
 *
 * Copies share the source, so they are cheap.
 */
class MIETTE_EXPORT NamedSource final : public SourceCode {
public:
    /**
     * @param name the name to show.
     * @param source any `SourceCode`, or text (see `TextSource` for who owns it).
     */
    template <source_code S>
    NamedSource(std::string name, S&& source)
        : source_(detail::share_source(std::forward<S>(source))), name_(std::move(name)) {}

    /** @brief The name. */
    [[nodiscard]] const std::string& name() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The source without its name. Not for a moved-from `NamedSource`. */
    [[nodiscard]] const SourceCode& inner() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The language, if it was set. */
    [[nodiscard]] const std::optional<std::string>& language() const noexcept MIETTE_LIFETIMEBOUND;

    /**
     * @brief Sets the language, for syntax highlighting.
     *
     * @param language its name, such as `C++` or `TOML`.
     * @return the changed source.
     */
    [[nodiscard]] NamedSource with_language(std::string language) &&;

    /** @brief The inner source's contents, with this source's name and language. */
    [[nodiscard]] result::Result<std::unique_ptr<SpanContents>, MietteError>
    read_span(const SourceSpan& span, std::size_t context_lines_before,
              std::size_t context_lines_after) const override;
    /** @brief The inner source's text, by this name. */
    [[nodiscard]] SourceIdentity identity() const noexcept override;

private:
    std::shared_ptr<const SourceCode> source_; ///< Null only after a move.
    std::string name_;
    std::optional<std::string> language_;
};

} // namespace miette
