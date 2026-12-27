/**
 * @file fix.cpp
 * @brief `Fix`, and applying fixes to a text.
 */
#include <miette/fix.hpp>

#include <iterator>
#include <optional>
#include <set>

#include "render/common.hpp"

namespace miette {

// --- Fix ----------------------------------------------------------------------------------------

Fix::Fix(std::string message) noexcept : message_(std::move(message)) {}

Fix Fix::replace(SourceSpan span, std::string replacement) && {
    edits_.emplace_back(span, std::move(replacement));
    return std::move(*this);
}

Fix Fix::insert(std::size_t offset, std::string text) && {
    return std::move(*this).replace(SourceSpan(offset, 0), std::move(text));
}

Fix Fix::remove(SourceSpan span) && { return std::move(*this).replace(span, std::string()); }

Fix Fix::maybe_incorrect() && noexcept {
    certain_ = false;
    return std::move(*this);
}

const std::string& Fix::message() const noexcept { return message_; }
const std::vector<FixEdit>& Fix::edits() const noexcept { return edits_; }
bool Fix::is_certain() const noexcept { return certain_; }

// --- FixError -----------------------------------------------------------------------------------

FixError::FixError(FixErrorKind kind, std::string fix) noexcept : kind_(kind), fix_(std::move(fix)) {}

FixErrorKind FixError::kind() const noexcept { return kind_; }
const std::string& FixError::fix() const noexcept { return fix_; }

std::string FixError::message() const {
    return kind_ == FixErrorKind::OutOfBounds ? "the fix `" + fix_ + "` isn't inside the source"
                                              : "the fix `" + fix_ + "` overlaps another";
}

std::string_view FixError::code() const noexcept {
    return kind_ == FixErrorKind::OutOfBounds ? "miette::fix_out_of_bounds" : "miette::fixes_overlap";
}

// --- applying -----------------------------------------------------------------------------------

namespace {

/** @brief An edit, and which fix it is from. */
struct Placed {
    const FixEdit* edit;
    std::size_t fix;

    [[nodiscard]] std::size_t start() const noexcept { return edit->span().offset(); }
    [[nodiscard]] std::size_t end() const noexcept { return rendering::end_of(edit->span()); }
};

/** @brief By offset. An insertion comes before what is replaced at the same offset. */
struct ByPlace {
    bool operator()(const Placed& a, const Placed& b) const noexcept {
        return a.start() != b.start() ? a.start() < b.start() : a.end() < b.end();
    }
};

/** @brief Edits that don't overlap; equal ones are in the order they were added. */
using Edits = std::multiset<Placed, ByPlace>;

/** @brief Whether two edits can't both be made; `a` isn't after `b`. */
bool overlap(const Placed& a, const Placed& b) noexcept {
    if (a.start() == b.start()) {
        return a.edit->span().is_empty() ? b.edit->span().is_empty() && a.fix != b.fix : true;
    }
    return a.end() > b.start();
}

/** @brief Adds the edits of a fix, or, when that isn't possible, none of them. */
std::optional<FixErrorKind> add(Edits& edits, const Fix& fix, std::size_t index, std::size_t size) {
    std::vector<Edits::iterator> added;
    const auto undo = [&](FixErrorKind kind) {
        for (const Edits::iterator it : added) {
            edits.erase(it);
        }
        return kind;
    };
    for (const FixEdit& edit : fix.edits()) {
        const Placed placed{&edit, index};
        if (placed.end() > size || placed.end() - placed.start() != edit.span().len()) {
            return undo(FixErrorKind::OutOfBounds);
        }
        // What is there doesn't overlap, so only the neighbors can be in the way.
        const auto after = edits.upper_bound(placed);
        if ((after != edits.begin() && overlap(*std::prev(after), placed)) ||
            (after != edits.end() && overlap(placed, *after))) {
            return undo(FixErrorKind::Overlap);
        }
        added.push_back(edits.insert(after, placed));
    }
    return std::nullopt;
}

/** @brief The text with the edits made. */
std::string edited(std::string_view source, const Edits& edits) {
    std::string text;
    std::size_t done = 0;
    for (const Placed& placed : edits) {
        text += source.substr(done, placed.start() - done);
        text += placed.edit->replacement();
        done = placed.end();
    }
    text += source.substr(done);
    return text;
}

} // namespace

result::Result<std::string, FixError> apply_fixes(std::string_view source, std::span<const Fix> fixes, FixLevel level) {
    Edits edits;
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        if (level == FixLevel::Certain && !fixes[i].is_certain()) {
            continue;
        }
        if (const std::optional<FixErrorKind> error = add(edits, fixes[i], i, source.size())) {
            return result::Err(FixError(*error, fixes[i].message()));
        }
    }
    return result::Ok(edited(source, edits));
}

FixedText apply_compatible_fixes(std::string_view source, std::span<const Fix> fixes, FixLevel level) {
    Edits edits;
    FixedText fixed;
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        if (level == FixLevel::Certain && !fixes[i].is_certain()) {
            continue;
        }
        if (add(edits, fixes[i], i, source.size()).has_value()) {
            fixed.skipped.push_back(fixes[i]);
        } else {
            ++fixed.applied;
        }
    }
    fixed.text = edited(source, edits);
    return fixed;
}

} // namespace miette
