/**
 * @file source_code.cpp
 * @brief Reads spans and the lines around them.
 *
 * The search for a span's lines (`context_info`) is ported from Rust's miette 7.6.0,
 * src/source_impls.rs, under the Apache License 2.0 (LICENSE-miette).
 */
#include <miette/source_code.hpp>

#include <algorithm>
#include <cassert>
#include <deque>
#include <functional>
#include <limits>

namespace miette {
namespace {

/** @brief What `read_span` returns. */
using ReadResult = result::Result<std::unique_ptr<SpanContents>, MietteError>;

/** @brief `a + b`, or the largest value when that overflows. */
constexpr std::size_t saturating_add(std::size_t a, std::size_t b) noexcept {
    return a > std::numeric_limits<std::size_t>::max() - b ? std::numeric_limits<std::size_t>::max() : a + b;
}

/** @brief `a - 1`, or 0. */
constexpr std::size_t saturating_dec(std::size_t a) noexcept { return a == 0 ? 0 : a - 1; }

/** @brief The number, from 0, of the line that the byte at `offset` is in, or the last one. */
std::size_t line_at(std::span<const std::size_t> line_starts, std::size_t offset) noexcept {
    return static_cast<std::size_t>(std::ranges::upper_bound(line_starts, offset) - line_starts.begin()) - 1;
}

/**
 * @brief Finds the lines of a span and its context, in one pass from the start of the text.
 *
 * When it is known where the lines start, the pass skips those that can't matter: the ones far before the span, and the
 * ones in the middle of it.
 *
 * Which bytes are returned at the edges (a span that ends in a line end, an empty span, a span one
 * past the end) decides what is rendered, so the steps are miette's, one by one.
 *
 * @param input the whole text.
 * @param span the bytes to find.
 * @param lines_before how many lines to add before the span.
 * @param lines_after how many lines to add after the span.
 * @param line_starts where the lines start, or nothing.
 * @return the contents, which refer to `input`, or `OutOfBounds`.
 */
ReadResult context_info(std::string_view input, const SourceSpan& span, std::size_t lines_before, std::size_t lines_after,
                        std::span<const std::size_t> line_starts) {
    // The last byte of the span; an empty span counts as the byte before it.
    const std::size_t last = saturating_dec(saturating_add(span.offset(), span.len()));
    const std::size_t last_or_start = saturating_add(span.offset(), saturating_dec(span.len()));

    std::size_t offset = 0;
    std::size_t line_count = 0;   // line ends so far
    std::size_t start_line = 0;   // the line of the first byte returned
    std::size_t start_column = 0; // the column of the span in its line
    std::deque<std::size_t> before_starts; // where the context lines before the span start
    std::size_t line_start = 0;            // where the current line starts
    std::size_t end_lines = 0;             // context lines after the span so far
    bool post_span = false;                // whether the span's last byte was read
    bool post_span_got_newline = false;    // whether the span's last line ended

    // Starts one line before the first line of context, so that everything above is as after a whole pass. The byte
    // before an empty span, which `last` is, can't be further back.
    const std::size_t skipped = saturating_add(lines_before, 1);
    if (!line_starts.empty() && line_at(line_starts, span.offset()) > skipped) {
        line_count = start_line = line_at(line_starts, span.offset()) - skipped;
        offset = line_start = line_starts[line_count];
    }

    while (offset < input.size()) {
        if (!line_starts.empty() && offset >= span.offset()) {
            // Between here and the line with the span's last byte, lines are only counted.
            const std::size_t line = line_at(line_starts, last);
            const std::size_t start = line_starts[line];
            line_starts = {};
            if (start > offset) {
                line_count = line;
                offset = line_start = start;
                continue; // that may be the end of the text
            }
        }
        const char c = input[offset];
        if (c == '\r' || c == '\n') {
            ++line_count;
            if (c == '\r' && offset + 1 < input.size() && input[offset + 1] == '\n') {
                ++offset; // `\r\n` is one line end
            }
            if (offset < span.offset()) {
                // Before the span: remember where this line started, and forget the line that is now too
                // far away to be context.
                start_column = 0;
                before_starts.push_back(line_start);
                if (before_starts.size() > lines_before) {
                    ++start_line;
                    before_starts.pop_front();
                }
            } else if (offset >= last_or_start && post_span) {
                // After the span: the first line end finishes the span's own line, and each later one
                // a line of context.
                start_column = 0;
                if (post_span_got_newline) {
                    ++end_lines;
                } else {
                    post_span_got_newline = true;
                }
                if (end_lines >= lines_after) {
                    ++offset;
                    break;
                }
            }
            line_start = offset + 1;
        } else if (offset < span.offset()) {
            ++start_column;
        }

        if (offset >= last) {
            post_span = true;
            // Without context lines, stop at the span's last byte and not at the end of its line.
            if (end_lines >= lines_after) {
                ++offset;
                break;
            }
        }
        ++offset;
    }

    if (offset < last) {
        return result::Err(MietteError::out_of_bounds());
    }

    // Start at the first context line. When no line ended before the span, that is the beginning of
    // the text; without context, it is the span itself.
    std::size_t start = 0;
    if (!before_starts.empty()) {
        start = before_starts.front();
    } else if (lines_before == 0) {
        start = span.offset();
    }
    if (start > offset) { // an empty span one past the end, where Rust's miette panics
        return result::Err(MietteError::out_of_bounds());
    }
    return result::Ok(std::unique_ptr<SpanContents>(
        std::make_unique<MietteSpanContents>(input.substr(start, offset - start), SourceSpan(start, offset - start),
                                             start_line, lines_before == 0 ? start_column : 0, line_count)));
}

/** @brief The contents of a `NamedSource`. It keeps the inner contents, which may own their data. */
class NamedContents final : public SpanContents {
public:
    NamedContents(std::unique_ptr<SpanContents> inner, std::string_view name, std::optional<std::string_view> language)
        : inner_(std::move(inner)), name_(name), language_(language) {}

    [[nodiscard]] std::string_view data() const override { return inner_->data(); }
    [[nodiscard]] SourceSpan span() const override { return inner_->span(); }
    [[nodiscard]] std::optional<std::string_view> name() const override { return name_; }
    [[nodiscard]] std::size_t line() const override { return inner_->line(); }
    [[nodiscard]] std::size_t column() const override { return inner_->column(); }
    [[nodiscard]] std::size_t line_count() const override { return inner_->line_count(); }
    [[nodiscard]] std::optional<std::string_view> language() const override { return language_; }

private:
    std::unique_ptr<SpanContents> inner_;
    std::string_view name_;
    std::optional<std::string_view> language_;
};

} // namespace

// --- SpanContents -------------------------------------------------------------------------------

SpanContents::~SpanContents() = default;
std::optional<std::string_view> SpanContents::name() const { return std::nullopt; }
std::optional<std::string_view> SpanContents::language() const { return std::nullopt; }

// --- MietteSpanContents -------------------------------------------------------------------------

MietteSpanContents::MietteSpanContents(std::string_view data, SourceSpan span, std::size_t line, std::size_t column,
                                       std::size_t line_count) noexcept
    : data_(data), span_(span), line_(line), column_(column), line_count_(line_count) {}

MietteSpanContents MietteSpanContents::new_named(std::string name, std::string_view data, SourceSpan span,
                                                 std::size_t line, std::size_t column, std::size_t line_count) {
    MietteSpanContents contents(data, span, line, column, line_count);
    contents.name_ = std::move(name);
    return contents;
}

MietteSpanContents MietteSpanContents::with_language(std::string language) && {
    language_ = std::move(language);
    return std::move(*this);
}

std::string_view MietteSpanContents::data() const { return data_; }
SourceSpan MietteSpanContents::span() const { return span_; }
std::optional<std::string_view> MietteSpanContents::name() const { return name_; }
std::size_t MietteSpanContents::line() const { return line_; }
std::size_t MietteSpanContents::column() const { return column_; }
std::size_t MietteSpanContents::line_count() const { return line_count_; }
std::optional<std::string_view> MietteSpanContents::language() const { return language_; }

// --- LineIndex ----------------------------------------------------------------------------------

namespace detail {

/** @brief The index of a text. */
struct LineIndex::Lines {
    std::vector<std::size_t> starts;
#ifndef NDEBUG
    std::size_t checksum; ///< Of the text, to notice when it changes.
#endif
};

LineIndex::~LineIndex() { delete lines_.load(std::memory_order_relaxed); } // NOLINT(*-owning-memory)

LineIndex& LineIndex::operator=(const LineIndex& other) noexcept {
    if (this != &other) {
        delete lines_.exchange(nullptr, std::memory_order_relaxed); // NOLINT(*-owning-memory)
        spent_.store(0, std::memory_order_relaxed);
    }
    return *this;
}

std::span<const std::size_t> LineIndex::starts(std::string_view text, std::size_t cost) const {
    constexpr std::size_t short_text = 4096;
    if (text.size() < short_text) {
        return {};
    }
    if (const Lines* lines = lines_.load(std::memory_order_acquire)) {
        assert(lines->checksum == std::hash<std::string_view>{}(text) && "the text a TextSource borrows was changed");
        return lines->starts;
    }
    // Finding every line costs one pass over the text, so it can wait until the reads together cost as much.
    if (spent_.fetch_add(cost, std::memory_order_relaxed) < text.size()) {
        return {};
    }
    auto found = std::make_unique<Lines>();
#ifndef NDEBUG
    found->checksum = std::hash<std::string_view>{}(text);
#endif
    found->starts.push_back(0);
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n' || (text[i] == '\r' && !(i + 1 < text.size() && text[i + 1] == '\n'))) {
            found->starts.push_back(i + 1);
        }
    }
    const Lines* lines = nullptr;
    if (lines_.compare_exchange_strong(lines, found.get(), std::memory_order_acq_rel, std::memory_order_acquire)) {
        return found.release()->starts;
    }
    return lines->starts; // another thread's
}

} // namespace detail

// --- SourceCode and TextSource ------------------------------------------------------------------

SourceCode::~SourceCode() = default;
SourceIdentity SourceCode::identity() const noexcept { return {.text = this}; }

TextSource::TextSource(std::string text) : TextSource(std::make_shared<const std::string>(std::move(text))) {}

TextSource::TextSource(std::vector<char> text) {
    // The view is made from the vector in its final place.
    auto owner = std::make_shared<const std::vector<char>>(std::move(text));
    text_ = std::string_view(owner->data(), owner->size());
    owner_ = std::move(owner);
}

TextSource::TextSource(std::shared_ptr<const std::string> text) noexcept
    : text_(text ? std::string_view(*text) : std::string_view()) {
    owner_ = std::move(text);
}

TextSource::TextSource(std::string_view text) noexcept : text_(text) {}

TextSource::TextSource(const char* text) noexcept : text_(text != nullptr ? std::string_view(text) : std::string_view()) {}

TextSource::~TextSource() = default;

std::string_view TextSource::text() const noexcept { return text_; }
SourceIdentity TextSource::identity() const noexcept { return {.text = text_.data(), .size = text_.size()}; }

ReadResult TextSource::read_span(const SourceSpan& span, std::size_t context_lines_before,
                                 std::size_t context_lines_after) const {
    const std::size_t cost = std::min(saturating_add(span.offset(), span.len()), text_.size());
    return context_info(text_, span, context_lines_before, context_lines_after, lines_.starts(text_, cost));
}

// --- NamedSource --------------------------------------------------------------------------------

const std::string& NamedSource::name() const noexcept { return name_; }
const SourceCode& NamedSource::inner() const noexcept { return *source_; }
const std::optional<std::string>& NamedSource::language() const noexcept { return language_; }

SourceIdentity NamedSource::identity() const noexcept {
    SourceIdentity identity = source_->identity();
    identity.name = name_;
    return identity;
}

NamedSource NamedSource::with_language(std::string language) && {
    language_ = std::move(language);
    return std::move(*this);
}

ReadResult NamedSource::read_span(const SourceSpan& span, std::size_t context_lines_before,
                                  std::size_t context_lines_after) const {
    if (!source_) { // moved from
        return result::Err(MietteError::out_of_bounds());
    }
    return source_->read_span(span, context_lines_before, context_lines_after)
        .map([&](std::unique_ptr<SpanContents> inner) -> std::unique_ptr<SpanContents> {
            return std::make_unique<NamedContents>(std::move(inner), name_, language_);
        });
}

} // namespace miette
