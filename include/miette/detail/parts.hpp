/**
 * @file parts.hpp
 * @brief Finds the parts of a diagnostic type (its message, code, labels, ...) and converts them to
 * the types handlers use. Not API: see `<miette/diagnostic.hpp>`.
 */
#pragma once

#include <concepts>
#include <exception>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include "../fix.hpp"
#include "../labeled_span.hpp"
#include "../source_code.hpp"

namespace miette {

enum class Severity;
class DiagnosticRef;
template <class T>
struct diagnostic_traits;

namespace detail {

/** @brief Whether the user specialized `diagnostic_traits<T>`. */
template <class T>
concept has_traits = !requires { typename diagnostic_traits<T>::miette_not_specialized; };

/**
 * @brief Whether `T` was written to be a diagnostic: it has `message()` or traits. Other types (an
 * exception, say) may have a member that is only named like a part, which is then ignored.
 */
template <class T>
concept intended_diagnostic = has_traits<T> || requires(const T& d) { d.message(); };

/**
 * @brief Takes any data member, but no static member function: for `is_data`, and never defined.
 *
 * `is_data` can't ask this in a nested requirement. MSVC evaluates one even after a requirement before it failed, and
 * `std::remove_reference_t` of a member that doesn't exist then crashes the compiler.
 */
template <class V>
    requires(!std::is_function_v<V>)
void data_member(const V& member);

/**
 * @brief Defines `<name>_part`, which finds the part `name` of a type: in its traits, or else as a
 * member function, or else as a data member.
 */
#define MIETTE_DETAIL_PART(name)                                                                                          \
    struct name##_part {                                                                                                  \
        template <class T>                                                                                                \
        static constexpr bool in_traits = requires(const T& d) { diagnostic_traits<T>::name(d); };                        \
        template <class T>                                                                                                \
        static constexpr bool is_function = !has_traits<T> && requires(const T& d) { d.name(); };                         \
        template <class T>                                                                                                \
        static constexpr bool is_data =                                                                                   \
            !has_traits<T> && !is_function<T> && requires(const T& d) { data_member((d.name)); };                         \
        template <class T>                                                                                                \
        static constexpr bool is_not_const = !has_traits<T> && !is_function<T> && requires(T& d) { d.name(); };           \
        template <class T>                                                                                                \
        static constexpr decltype(auto) get(const T& d) {                                                                 \
            if constexpr (in_traits<T>) {                                                                                 \
                return diagnostic_traits<T>::name(d);                                                                     \
            } else if constexpr (is_function<T>) {                                                                        \
                return d.name();                                                                                          \
            } else {                                                                                                      \
                return (d.name);                                                                                          \
            }                                                                                                             \
        }                                                                                                                 \
    }

// `src` isn't a part of its own: it is another name for a source code data member.
MIETTE_DETAIL_PART(message);
MIETTE_DETAIL_PART(code);
MIETTE_DETAIL_PART(severity);
MIETTE_DETAIL_PART(help);
MIETTE_DETAIL_PART(url);
MIETTE_DETAIL_PART(source_code);
MIETTE_DETAIL_PART(src);
MIETTE_DETAIL_PART(labels);
MIETTE_DETAIL_PART(fixes);
MIETTE_DETAIL_PART(related);
MIETTE_DETAIL_PART(diagnostic_source);
MIETTE_DETAIL_PART(source);
MIETTE_DETAIL_PART(exit_code);

#undef MIETTE_DETAIL_PART

/** @brief What `Part::get` returns for a `T`. */
template <class Part, class T>
using part_t = decltype(Part::get(std::declval<const T&>()));

// --- texts --------------------------------------------------------------------------------------

// Each kind of part has a concept for the types it may have, and a function that converts them.

/** @brief A `std::optional`, a `result::Option` or similar. */
template <class V>
concept optional_like = requires(const V& v) {
    { v.has_value() } -> std::convertible_to<bool>;
    *v;
};

/**
 * @brief Whether `std::format` takes a `V`. Not for ranges: C++23 formats them and C++20 doesn't, and
 * what a type's parts are mustn't depend on that.
 */
template <class V>
concept formattable = !std::ranges::range<V> && std::is_default_constructible_v<std::formatter<V, char>>;

/** @brief Whether `V` can be a text: a string, an error code, or anything with a formatter. */
template <class V>
constexpr bool is_plain_text() {
    return std::is_convertible_v<const V&, std::string_view> || std::is_same_v<V, std::error_code> || formattable<V>;
}

/** @brief Whether `V` is a text or an optional one; for the concept `text`. */
template <class V>
constexpr bool is_text() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_void_v<Value>) {
        return false;
    } else if constexpr (std::is_same_v<Value, std::nullopt_t>) {
        return true;
    } else if constexpr (optional_like<Value>) {
        return is_plain_text<std::remove_cvref_t<decltype(*std::declval<const Value&>())>>();
    } else {
        return is_plain_text<std::decay_t<Value>>();
    }
}

/** @brief A text, or an optional one. */
template <class V>
concept text = is_text<V>();

/**
 * @brief Converts a text part.
 *
 * @param value what the diagnostic returned.
 * @return the text, or nothing for an empty optional or a null `const char*`.
 */
template <text V>
[[nodiscard]] std::optional<std::string> to_text(const V& value) {
    if constexpr (std::is_same_v<V, std::nullopt_t>) {
        return std::nullopt;
    } else if constexpr (optional_like<V>) {
        return value.has_value() ? to_text(*value) : std::nullopt;
    } else if constexpr (std::is_pointer_v<V> && std::is_convertible_v<const V&, std::string_view>) {
        return value != nullptr ? std::optional<std::string>(value) : std::nullopt;
    } else if constexpr (std::is_convertible_v<const V&, std::string_view>) {
        return std::string(static_cast<std::string_view>(value));
    } else if constexpr (std::is_same_v<V, std::error_code>) {
        return std::format("{}::{}", value.category().name(), value.value());
    } else {
        return std::format("{}", value);
    }
}

// --- severity -----------------------------------------------------------------------------------

/** @brief A `Severity`, or an optional one. */
template <class V>
concept severity_value = std::convertible_to<V, std::optional<Severity>>;

// --- exit status --------------------------------------------------------------------------------

/** @brief An exit status, or an optional one. */
template <class V>
concept exit_status = std::convertible_to<V, std::optional<int>>;

// --- source code --------------------------------------------------------------------------------

/** @brief A pointer, a smart pointer or an optional: something that has a value or not. */
template <class V>
concept nullable = optional_like<std::remove_cvref_t<V>> || (requires(const std::remove_cvref_t<V>& v) {
                       *v;
                       static_cast<bool>(v);
                   });

/** @brief Whether the object behind a returned `V` still exists after the call. */
template <class V>
inline constexpr bool outlives_call = std::is_lvalue_reference_v<V> || std::is_pointer_v<V>;

/** @brief Something that refers to a `SourceCode`: a pointer or a reference to one that is kept elsewhere. */
template <class V>
constexpr bool is_source_ref() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_null_pointer_v<Value>) {
        return true;
    } else if constexpr (std::is_void_v<Value> || !outlives_call<V>) {
        return false;
    } else if constexpr (nullable<Value>) {
        return std::is_convertible_v<decltype(&*std::declval<const Value&>()), const SourceCode*>;
    } else {
        return std::is_base_of_v<SourceCode, Value>;
    }
}

/** @brief Satisfied by what `source_code()` may return. */
template <class V>
concept source_ref = is_source_ref<V>();

/** @brief Converts a source code part to a pointer, null when there is none. */
template <source_ref V>
[[nodiscard]] const SourceCode* to_source(V&& value) noexcept {
    if constexpr (std::is_null_pointer_v<std::remove_cvref_t<V>>) {
        return nullptr;
    } else if constexpr (nullable<V>) {
        return static_cast<bool>(value) ? &*value : nullptr;
    } else {
        return &value;
    }
}

// --- labels -------------------------------------------------------------------------------------

/** @brief A range of labels, a single label, or an optional one of either. */
template <class V>
constexpr bool is_labels() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_void_v<Value>) {
        return false;
    } else if constexpr (std::is_convertible_v<const Value&, LabeledSpan> || std::is_base_of_v<SourceSpan, Value>) {
        return true;
    } else if constexpr (optional_like<Value>) {
        return is_labels<decltype(*std::declval<const Value&>())>();
    } else if constexpr (std::ranges::input_range<V>) {
        // A range of itself (std::filesystem::path) would recurse forever.
        if constexpr (std::is_same_v<std::remove_cvref_t<std::ranges::range_reference_t<V>>, Value>) {
            return false;
        } else {
            return is_labels<std::ranges::range_reference_t<V>>();
        }
    } else {
        return false;
    }
}

/** @brief Satisfied by what `labels()` may return, and by the members `MIETTE_LABELS` takes. */
template <class V>
concept label_values = is_labels<V>();

/** @brief Appends the labels in `value` to `labels`. A plain `SourceSpan` is underlined. */
template <label_values V>
void append_labels(std::vector<LabeledSpan>& labels, V&& value) {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_convertible_v<const Value&, LabeledSpan>) {
        labels.push_back(static_cast<LabeledSpan>(std::forward<V>(value)));
    } else if constexpr (std::is_base_of_v<SourceSpan, Value>) {
        labels.push_back(LabeledSpan::underline(value));
    } else if constexpr (optional_like<Value>) {
        if (value.has_value()) {
            append_labels(labels, *value);
        }
    } else {
        for (auto&& label : value) {
            append_labels(labels, std::forward<decltype(label)>(label));
        }
    }
}

/** @brief The labels in every one of `values`: what `MIETTE_LABELS` returns. */
template <class... Vs>
[[nodiscard]] std::vector<LabeledSpan> collect_labels(const Vs&... values) {
    static_assert((label_values<const Vs&> && ...),
                  "MIETTE_LABELS: every member must be a Label, a LabeledSpan or a SourceSpan, or an optional or a "
                  "range of them");
    std::vector<LabeledSpan> labels;
    (append_labels(labels, values), ...);
    return labels;
}

// --- fixes --------------------------------------------------------------------------------------

/** @brief A range of fixes, a single fix, or an optional one of either. */
template <class V>
constexpr bool is_fixes() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_void_v<Value>) {
        return false;
    } else if constexpr (std::is_same_v<Value, Fix>) {
        return true;
    } else if constexpr (optional_like<Value>) { // before ranges: in C++26, std::optional is one
        return is_fixes<decltype(*std::declval<const Value&>())>();
    } else if constexpr (std::ranges::input_range<V>) {
        return std::is_same_v<std::remove_cvref_t<std::ranges::range_reference_t<V>>, Fix>;
    } else {
        return false;
    }
}

/** @brief Satisfied by what `fixes()` may return. */
template <class V>
concept fix_values = is_fixes<V>();

/** @brief Appends the fixes in `value` to `fixes`. */
template <fix_values V>
void append_fixes(std::vector<Fix>& fixes, V&& value) {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_same_v<Value, Fix>) {
        fixes.push_back(std::forward<V>(value));
    } else if constexpr (optional_like<Value>) {
        if (value.has_value()) {
            append_fixes(fixes, *value);
        }
    } else {
        for (auto&& fix : value) {
            fixes.push_back(std::forward<decltype(fix)>(fix));
        }
    }
}

} // namespace detail
} // namespace miette
