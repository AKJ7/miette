/**
 * @file diagnostic.hpp
 * @brief What a diagnostic is: the `diagnostic` concept, `diagnostic_traits`, `Severity`, and
 * `DiagnosticRef`, a reference to any diagnostic.
 *
 * A type is a diagnostic when it has a `message()`. Its other parts are optional, and found by name:
 *
 * | Member (`const`)      | Meaning                                              | Without it         |
 * | --------------------- | ---------------------------------------------------- | ------------------ |
 * | `message()`           | what went wrong                                      | not a diagnostic   |
 * | `code()`              | a unique code, such as `cx::manifest::bad_version`   | none               |
 * | `severity()`          | a `Severity`                                         | `Severity::Error`  |
 * | `help()`              | advice                                               | none               |
 * | `url()`               | where to read more                                   | none               |
 * | `source_code()`       | the `SourceCode` the labels are in                   | none               |
 * | `labels()`            | a range of `LabeledSpan`s                            | none               |
 * | `fixes()`             | a range of `Fix`es, which change the source code       | none               |
 * | `related()`           | a range of other diagnostics                         | none               |
 * | `diagnostic_source()` | the cause, itself a diagnostic to show in full       | `source()`         |
 * | `source()`            | the cause, of which the message is shown             | `diagnostic_source()` |
 * | `exit_code()`         | the status a program ending with it exits with       | none, which means 1 |
 *
 * - `message()`, `code()`, `help()` and `url()` return a string or anything `std::format` takes, or
 *   a `std::optional` of that.
 * - `code`, `help`, `url`, `severity` and `source_code` can also be data members, usually
 *   `static constexpr`. A `NamedSource` or other `SourceCode` member called `src` is found too.
 * - `source_code()`, `diagnostic_source()` and `source()` refer to something the diagnostic keeps:
 *   they return a pointer (null for none) or a reference, and the last two also a `DiagnosticRef`.
 * - `related()` returns diagnostics, pointers to diagnostics, or `DiagnosticRef`s.
 * - `exit_code()` returns an `int` or an optional one. A `static constexpr int exit_code` works too; a data member of
 *   each object doesn't, because it is usually the status of some other program.
 *
 * `static_assert(miette::check_diagnostic<T>())` reports members with the wrong type.
 */
#pragma once

#include <concepts>
#include <exception>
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

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "detail/parts.hpp"
#include "fix.hpp"
#include "labeled_span.hpp"
#include "macros.hpp"
#include "source_code.hpp"

namespace miette {

class Report;
class MietteDiagnostic;
class EmittedErrors;

/** @brief How bad a diagnostic is, from the least to the most severe. */
enum class Severity {
    Advice,  ///< Something could be done better.
    Warning, ///< Something is probably wrong.
    Error,   ///< Something failed. The default.
};

/**
 * @brief Makes a diagnostic of a type you can't add members to.
 *
 * Specialize it with the members of a diagnostic as static functions that take a `const T&`. The
 * type's own members are then ignored.
 *
 * @code
 * template <>
 * struct miette::diagnostic_traits<lib::ParseError> {
 *     static std::string message(const lib::ParseError& e) { return e.text; }
 *     static std::string_view code(const lib::ParseError&) { return "lib::parse"; }
 * };
 * @endcode
 */
template <class T>
struct diagnostic_traits {
    /** @cond MIETTE_INTERNAL */
    using miette_not_specialized = void;
    /** @endcond */
};

/** @brief `std::error_code` is a diagnostic: its message, and `<category>::<value>` as its code. */
template <>
struct diagnostic_traits<std::error_code> {
    /** @brief The error's message. */
    static std::string message(const std::error_code& error) { return error.message(); }
    /** @brief The category and the value, such as `generic::2`. */
    static std::error_code code(const std::error_code& error) { return error; }
};

namespace detail {

/** @brief Whether a `T` has a usable message. An exception without a `message()` has `what()`. */
template <class T>
constexpr bool is_diagnostic() {
    if constexpr (message_part::in_traits<T> || message_part::is_function<T>) {
        return text<part_t<message_part, T>>;
    } else {
        return !has_traits<T> && std::derived_from<T, std::exception>;
    }
}

} // namespace detail

/**
 * @brief Satisfied by diagnostics: types with a `message()`, types with `diagnostic_traits`,
 * exceptions and `std::error_code`.
 */
template <class T>
concept diagnostic = std::is_object_v<std::remove_cvref_t<T>> && detail::is_diagnostic<std::remove_cvref_t<T>>();

namespace detail {

/** @brief Calls a function for a diagnostic, without knowing the function's type. */
struct Visitor {
    void* function;
    void (*call)(void* function, DiagnosticRef diagnostic);
};

/** @brief The parts of one diagnostic type, as functions of an erased pointer to it. */
struct DiagnosticTable {
    const void* (*tag)() noexcept;
    std::string (*message)(const void*);
    std::optional<std::string> (*code)(const void*);
    Severity (*severity)(const void*);
    std::optional<std::string> (*help)(const void*);
    std::optional<std::string> (*url)(const void*);
    const SourceCode* (*source_code)(const void*);
    std::vector<LabeledSpan> (*labels)(const void*);
    std::vector<Fix> (*fixes)(const void*);
    void (*related)(const void*, Visitor);
    std::optional<DiagnosticRef> (*diagnostic_source)(const void*);
    std::optional<DiagnosticRef> (*source)(const void*);
    std::optional<int> (*exit_code)(const void*);
};

/**
 * @brief Its address identifies `T`. Not const, so no linker merges the tags of two types; and visible, so that a program and
 * its shared libraries have the same one, except on Windows.
 */
template <class T>
MIETTE_DETAIL_VISIBLE inline char type_tag = 0;

/** @brief Finds the tag of a type. */
template <class T>
struct TypeTag {
    static const void* get() noexcept { return &type_tag<T>; }
};

// The library itself makes reports of these types, so their tags are in it, also when it is a DLL.
template <>
struct MIETTE_EXPORT TypeTag<MietteDiagnostic> {
    static const void* get() noexcept;
};
template <>
struct MIETTE_EXPORT TypeTag<EmittedErrors> {
    static const void* get() noexcept;
};
template <>
struct MIETTE_EXPORT TypeTag<std::exception_ptr> {
    static const void* get() noexcept;
};

/** @brief The `DiagnosticTable` of `T`, defined below. */
template <class T>
struct Erased;

} // namespace detail

/**
 * @brief A reference to a diagnostic of any type: Rust's `&dyn Diagnostic`.
 *
 * It is two pointers, made to be passed by value, and doesn't keep the diagnostic alive. Every
 * diagnostic converts to it:
 *
 * @code
 * void print(miette::DiagnosticRef d);
 * print(BadVersion{...});
 * @endcode
 */
class DiagnosticRef {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @param diagnostic the diagnostic, which must outlive the reference. */
    template <class D>
        requires(!std::same_as<D, DiagnosticRef> && !std::same_as<D, Report> && diagnostic<D>)
    DiagnosticRef(MIETTE_LIFETIMEBOUND const D& diagnostic) noexcept
        : object_(std::addressof(diagnostic)), table_(&detail::Erased<D>::table) {}

    /** @param report refers to the diagnostic in it: the same as `report.diagnostic()`. */
    template <std::same_as<Report> R>
    DiagnosticRef(MIETTE_LIFETIMEBOUND const R& report) noexcept : DiagnosticRef(report.diagnostic()) {}

    // --- the parts ------------------------------------------------------------------------------

    /** @brief What went wrong. */
    [[nodiscard]] std::string message() const { return table_->message(object_); }
    /** @brief The unique code, if there is one. */
    [[nodiscard]] std::optional<std::string> code() const { return table_->code(object_); }
    /** @brief The severity; `Severity::Error` if the diagnostic doesn't say. */
    [[nodiscard]] Severity severity() const { return table_->severity(object_); }
    /** @brief The advice, if there is any. */
    [[nodiscard]] std::optional<std::string> help() const { return table_->help(object_); }
    /** @brief Where to read more, if there is such a place. */
    [[nodiscard]] std::optional<std::string> url() const { return table_->url(object_); }
    /** @brief The source the labels are in, or null. */
    [[nodiscard]] const SourceCode* source_code() const { return table_->source_code(object_); }
    /** @brief The labels, in the diagnostic's order. */
    [[nodiscard]] std::vector<LabeledSpan> labels() const { return table_->labels(object_); }
    /** @brief The changes to the source code that solve the problem, in the diagnostic's order. */
    [[nodiscard]] std::vector<Fix> fixes() const { return table_->fixes(object_); }

    /**
     * @brief Calls `f` with a `DiagnosticRef` for each related diagnostic.
     *
     * A diagnostic may make its related diagnostics on the fly, so the references are only valid
     * during the call.
     *
     * @param f a function that takes a `DiagnosticRef`; what it returns is ignored.
     */
    template <std::invocable<DiagnosticRef> F>
    void for_each_related(F&& f) const {
        using Function = std::remove_reference_t<F>;
        table_->related(object_, {const_cast<void*>(static_cast<const void*>(std::addressof(f))),
                                  [](void* function, DiagnosticRef related) {
                                      static_cast<void>(std::invoke(*static_cast<Function*>(function), related));
                                  }});
    }

    /** @brief The cause to show in full, if there is one. */
    [[nodiscard]] std::optional<DiagnosticRef> diagnostic_source() const { return table_->diagnostic_source(object_); }
    /** @brief The cause, if there is one. */
    [[nodiscard]] std::optional<DiagnosticRef> source() const { return table_->source(object_); }
    /** @brief The status a program that ends with this error exits with, if the diagnostic says: see `RESULT_MAIN`. */
    [[nodiscard]] std::optional<int> exit_code() const { return table_->exit_code(object_); }

    // --- the original type ----------------------------------------------------------------------

    /** @brief Whether this refers to a `D`, made from a `D` (and not from a base of it). */
    template <class D>
    [[nodiscard]] bool is() const noexcept {
        return table_->tag() == detail::TypeTag<D>::get();
    }

    /** @brief The diagnostic if `is<D>()`, or null. */
    template <class D>
    [[nodiscard]] const D* downcast_ref() const noexcept {
        return is<D>() ? static_cast<const D*>(object_) : nullptr;
    }

    /** @cond MIETTE_INTERNAL */
    /** @brief Whether both refer to the same object, as the same type. */
    [[nodiscard]] bool same_as(DiagnosticRef other) const noexcept {
        return object_ == other.object_ && table_->tag() == other.table_->tag();
    }
    /** @endcond */

private:
    const void* object_;                   ///< The diagnostic.
    const detail::DiagnosticTable* table_; ///< How to read it, for its type.
};

namespace detail {

/** @brief Something that refers to a diagnostic kept elsewhere: a pointer, a reference or a `DiagnosticRef`. */
template <class V>
constexpr bool is_diagnostic_ref() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_void_v<Value>) {
        return false;
    } else if constexpr (std::is_same_v<Value, DiagnosticRef> || std::is_same_v<Value, std::optional<DiagnosticRef>> ||
                         std::is_same_v<Value, std::nullopt_t> || std::is_null_pointer_v<Value>) {
        return true;
    } else if constexpr (!outlives_call<V>) {
        return false;
    } else if constexpr (diagnostic<Value>) {
        return true;
    } else if constexpr (nullable<Value>) {
        return diagnostic<decltype(*std::declval<const Value&>())>;
    } else {
        return false;
    }
}

/** @brief Satisfied by what `diagnostic_source()` and `source()` may return. */
template <class V>
concept diagnostic_ref = is_diagnostic_ref<V>();

/** @brief Converts what `is_diagnostic_ref` allows, and also (for `related()`) owners that live long enough. */
template <class V>
[[nodiscard]] std::optional<DiagnosticRef> to_ref(const V& value) {
    if constexpr (std::is_same_v<V, std::nullopt_t> || std::is_null_pointer_v<V>) {
        return std::nullopt;
    } else if constexpr (diagnostic<V>) {
        return DiagnosticRef(value);
    } else {
        return static_cast<bool>(value) ? std::optional<DiagnosticRef>(*value) : std::nullopt;
    }
}

/**
 * @brief Whether the `V` returned for one kind of cause also serves as the other: when its static
 * type says that it is a diagnostic, and not just any exception or a `DiagnosticRef`.
 */
template <class V>
constexpr bool serves_both() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_same_v<Value, DiagnosticRef>) {
        return false;
    } else if constexpr (diagnostic<Value>) {
        return intended_diagnostic<Value> && !std::is_same_v<Value, std::error_code>;
    } else if constexpr (nullable<Value>) {
        return serves_both<decltype(*std::declval<const Value&>())>();
    } else {
        return false;
    }
}

/** @brief A range of diagnostics or of pointers to them, or an optional one. */
template <class V>
constexpr bool is_related() {
    using Value = std::remove_cvref_t<V>;
    if constexpr (std::is_void_v<Value>) {
        return false;
    } else if constexpr (optional_like<Value>) { // before ranges: in C++26, std::optional is one
        return is_related<decltype(*std::declval<const Value&>())>();
    } else if constexpr (std::ranges::input_range<V>) {
        using Item = std::remove_cvref_t<std::ranges::range_reference_t<V>>;
        if constexpr (diagnostic<Item>) {
            return true;
        } else if constexpr (nullable<Item>) {
            return diagnostic<decltype(*std::declval<const Item&>())>;
        } else {
            return false;
        }
    } else {
        return false;
    }
}

/** @brief Satisfied by what `related()` may return. */
template <class V>
concept related_values = is_related<V>();

/** @brief Calls `visitor` for each diagnostic in `value`; null pointers are skipped. */
template <related_values V>
void visit_related(V&& value, Visitor visitor) {
    if constexpr (optional_like<std::remove_cvref_t<V>>) {
        if (value.has_value()) {
            visit_related(*value, visitor);
        }
    } else {
        for (auto&& item : value) {
            if (const std::optional<DiagnosticRef> ref = to_ref(item)) {
                visitor.call(visitor.function, *ref);
            }
        }
    }
}

// Whether a part is there. A function of a type that is meant to be a diagnostic counts whatever it
// returns, so that a wrong type is an error; other members only count when their type is usable.

/** @brief Whether the part `Part` of `T`, whose type is `Usable` or not, counts as being there. */
template <class Part, class T, bool Usable>
inline constexpr bool part_counts =
    Usable || (intended_diagnostic<T> && (Part::template in_traits<T> || Part::template is_function<T>));

/** @brief Defines `has_<name><T>()`: whether `T` has the part, as a function or a data member. */
#define MIETTE_DETAIL_HAS(name, concept_name)                                                                             \
    template <class T>                                                                                                    \
    constexpr bool has_##name() {                                                                                         \
        if constexpr (name##_part::in_traits<T> || name##_part::is_function<T> || name##_part::is_data<T>) {              \
            return part_counts<name##_part, T, concept_name<part_t<name##_part, T>>>;                                     \
        } else {                                                                                                          \
            return false;                                                                                                 \
        }                                                                                                                 \
    }

/** @brief Like `MIETTE_DETAIL_HAS`, for the parts that can't be data members. */
#define MIETTE_DETAIL_HAS_FUNCTION(name, concept_name)                                                                    \
    template <class T>                                                                                                    \
    constexpr bool has_##name() {                                                                                         \
        if constexpr (name##_part::in_traits<T> || name##_part::is_function<T>) {                                         \
            return part_counts<name##_part, T, concept_name<part_t<name##_part, T>>>;                                     \
        } else {                                                                                                          \
            return false;                                                                                                 \
        }                                                                                                                 \
    }

MIETTE_DETAIL_HAS(code, text)
MIETTE_DETAIL_HAS(help, text)
MIETTE_DETAIL_HAS(url, text)
MIETTE_DETAIL_HAS(severity, severity_value)
MIETTE_DETAIL_HAS(source_code, source_ref)
MIETTE_DETAIL_HAS_FUNCTION(labels, label_values)
MIETTE_DETAIL_HAS_FUNCTION(fixes, fix_values)
MIETTE_DETAIL_HAS_FUNCTION(related, related_values)
MIETTE_DETAIL_HAS_FUNCTION(diagnostic_source, diagnostic_ref)
MIETTE_DETAIL_HAS_FUNCTION(source, diagnostic_ref)

/**
 * @brief Whether `T` says which status a program exits with: a function, or a static data member. Another data member
 * called `exit_code` is usually the status of some other program.
 */
template <class T>
constexpr bool has_exit_code() {
    if constexpr (exit_code_part::in_traits<T> || exit_code_part::is_function<T>) {
        return part_counts<exit_code_part, T, exit_status<part_t<exit_code_part, T>>>;
    } else if constexpr (exit_code_part::is_data<T>) {
        return requires { requires !std::is_member_pointer_v<decltype(&T::exit_code)>; } &&
               exit_status<part_t<exit_code_part, T>>;
    } else {
        return false;
    }
}

#undef MIETTE_DETAIL_HAS
#undef MIETTE_DETAIL_HAS_FUNCTION

/** @brief Whether `T` is one of the library's wrappers, which pass on the related diagnostics of another. */
template <class T>
concept forwards_related = requires(const T& d, void (*f)(DiagnosticRef)) { d.for_each_related(f); };

/** @brief The same for `diagnostic_traits` that pass them on. */
template <class T>
concept traits_forward_related =
    requires(const T& d, void (*f)(DiagnosticRef)) { diagnostic_traits<T>::for_each_related(d, f); };

/** @brief Whether `T` keeps its source code in a data member called `src`. */
template <class T>
constexpr bool has_src() {
    if constexpr (src_part::is_data<T>) {
        return source_ref<part_t<src_part, T>>;
    } else {
        return false;
    }
}

/** @brief `serves_both` for what the part returns, or false when it doesn't exist. */
template <class Part, class T, bool Exists>
constexpr bool part_serves_both() {
    if constexpr (Exists) {
        return serves_both<part_t<Part, T>>();
    } else {
        return false;
    }
}

// What each part may be, for the messages of the static_asserts.
#define MIETTE_DETAIL_TEXT_TYPES "a string, something std::format takes, or a std::optional of one"
#define MIETTE_DETAIL_SOURCE_TYPES                                                                                        \
    "a pointer or a reference to a miette::SourceCode that the diagnostic keeps (a NamedSource, for example)"
#define MIETTE_DETAIL_LABEL_TYPES "a range of miette::LabeledSpan"
#define MIETTE_DETAIL_FIX_TYPES "a range of miette::Fix"
#define MIETTE_DETAIL_RELATED_TYPES "a range of diagnostics, of pointers to them, or of miette::DiagnosticRef"
#define MIETTE_DETAIL_CAUSE_TYPES                                                                                         \
    "a pointer or a reference to a diagnostic that this one keeps, or a miette::DiagnosticRef"

/**
 * @brief The functions of the `DiagnosticTable` of `T`.
 *
 * Each one casts the pointer back, reads the part if `T` has it, and converts it to the type handlers
 * use. A part with a type that can't be converted is an error here, where its name is known.
 */
template <class T>
struct Erased {
    /** @brief The diagnostic behind the erased pointer. */
    static const T& self(const void* object) noexcept { return *static_cast<const T*>(object); }

    /** @brief `TypeTag<T>::get`, whose own address isn't a constant when it is in a DLL. */
    static const void* tag() noexcept { return TypeTag<T>::get(); }

    static std::string message(const void* object) {
        if constexpr (message_part::in_traits<T> || message_part::is_function<T>) {
            return to_text(message_part::get(self(object))).value_or(std::string());
        } else {
            return self(object).what();
        }
    }

    static std::optional<std::string> code(const void* object) {
        if constexpr (has_code<T>()) {
            static_assert(text<part_t<code_part, T>>, "a diagnostic's code() must return " MIETTE_DETAIL_TEXT_TYPES);
            return to_text(code_part::get(self(object)));
        } else {
            return std::nullopt;
        }
    }

    static Severity severity(const void* object) {
        if constexpr (has_severity<T>()) {
            static_assert(severity_value<part_t<severity_part, T>>,
                          "a diagnostic's severity() must return a miette::Severity or a std::optional of one");
            const std::optional<Severity> severity = severity_part::get(self(object));
            return severity.value_or(Severity::Error);
        } else {
            return Severity::Error;
        }
    }

    static std::optional<std::string> help(const void* object) {
        if constexpr (has_help<T>()) {
            static_assert(text<part_t<help_part, T>>, "a diagnostic's help() must return " MIETTE_DETAIL_TEXT_TYPES);
            return to_text(help_part::get(self(object)));
        } else {
            return std::nullopt;
        }
    }

    static std::optional<std::string> url(const void* object) {
        if constexpr (has_url<T>()) {
            static_assert(text<part_t<url_part, T>>, "a diagnostic's url() must return " MIETTE_DETAIL_TEXT_TYPES);
            return to_text(url_part::get(self(object)));
        } else {
            return std::nullopt;
        }
    }

    static const SourceCode* source_code(const void* object) {
        if constexpr (has_source_code<T>()) {
            static_assert(source_ref<part_t<source_code_part, T>>,
                          "a diagnostic's source_code() must return " MIETTE_DETAIL_SOURCE_TYPES);
            return to_source(source_code_part::get(self(object)));
        } else if constexpr (has_src<T>()) {
            return to_source(src_part::get(self(object)));
        } else {
            return nullptr;
        }
    }

    static std::vector<LabeledSpan> labels(const void* object) {
        std::vector<LabeledSpan> labels;
        if constexpr (has_labels<T>()) {
            static_assert(label_values<part_t<labels_part, T>>,
                          "a diagnostic's labels() must return " MIETTE_DETAIL_LABEL_TYPES);
            append_labels(labels, labels_part::get(self(object)));
        }
        return labels;
    }

    static std::vector<Fix> fixes(const void* object) {
        std::vector<Fix> fixes;
        if constexpr (has_fixes<T>()) {
            static_assert(fix_values<part_t<fixes_part, T>>, "a diagnostic's fixes() must return " MIETTE_DETAIL_FIX_TYPES);
            append_fixes(fixes, fixes_part::get(self(object)));
        }
        return fixes;
    }

    static void related(const void* object, Visitor visitor) {
        if constexpr (has_related<T>()) {
            static_assert(related_values<part_t<related_part, T>>,
                          "a diagnostic's related() must return " MIETTE_DETAIL_RELATED_TYPES);
            visit_related(related_part::get(self(object)), visitor);
        } else if constexpr (forwards_related<T>) {
            self(object).for_each_related([&](DiagnosticRef related) { visitor.call(visitor.function, related); });
        } else if constexpr (traits_forward_related<T>) {
            diagnostic_traits<T>::for_each_related(
                self(object), [&](DiagnosticRef related) { visitor.call(visitor.function, related); });
        }
    }

    static std::optional<DiagnosticRef> diagnostic_source(const void* object) {
        if constexpr (has_diagnostic_source<T>()) {
            static_assert(diagnostic_ref<part_t<diagnostic_source_part, T>>,
                          "a diagnostic's diagnostic_source() must return " MIETTE_DETAIL_CAUSE_TYPES);
            return to_ref(diagnostic_source_part::get(self(object)));
        } else if constexpr (part_serves_both<source_part, T, has_source<T>()>()) {
            return source(object);
        } else {
            return std::nullopt;
        }
    }

    static std::optional<DiagnosticRef> source(const void* object) {
        if constexpr (has_source<T>()) {
            static_assert(diagnostic_ref<part_t<source_part, T>>,
                          "a diagnostic's source() must return " MIETTE_DETAIL_CAUSE_TYPES);
            return to_ref(source_part::get(self(object)));
        } else if constexpr (has_diagnostic_source<T>()) {
            return diagnostic_source(object);
        } else {
            return std::nullopt;
        }
    }

    static std::optional<int> exit_code(const void* object) {
        if constexpr (has_exit_code<T>()) {
            static_assert(exit_status<part_t<exit_code_part, T>>,
                          "a diagnostic's exit_code() must return an int or a std::optional of one");
            return exit_code_part::get(self(object));
        } else {
            return std::nullopt;
        }
    }

    /** @brief What a `DiagnosticRef` to a `T` points to. */
    static constexpr DiagnosticTable table{&tag,         &message, &code,  &severity, &help,              &url,
                                           &source_code, &labels,  &fixes, &related,  &diagnostic_source, &source,
                                           &exit_code};
};

/** @brief The part has a usable type, or isn't there. */
template <class Part, class T, template <class> class Usable>
constexpr bool part_is_fine() {
    if constexpr (Part::template in_traits<T> || Part::template is_function<T> || Part::template is_data<T>) {
        return Usable<part_t<Part, T>>::value;
    } else {
        return true;
    }
}

// The concepts above as templates, to pass them to `part_is_fine`.

template <class V>
struct UsableText : std::bool_constant<text<V>> {};
template <class V>
struct UsableSeverity : std::bool_constant<severity_value<V>> {};
template <class V>
struct UsableSource : std::bool_constant<source_ref<V>> {};
template <class V>
struct UsableLabels : std::bool_constant<label_values<V>> {};
template <class V>
struct UsableFixes : std::bool_constant<fix_values<V>> {};
template <class V>
struct UsableRelated : std::bool_constant<related_values<V>> {};
template <class V>
struct UsableStatus : std::bool_constant<exit_status<V>> {};
template <class V>
struct UsableCause : std::bool_constant<diagnostic_ref<V>> {};

/** @brief Fails to compile, with one message per member, if `T` has a part that can't be used. */
template <class T>
consteval bool check_diagnostic() {
    static_assert(!message_part::is_not_const<T>, "a diagnostic's message() must be const");
    static_assert(diagnostic<T> || message_part::is_not_const<T>,
                  "a diagnostic needs a message() that returns " MIETTE_DETAIL_TEXT_TYPES);
    static_assert(!code_part::is_not_const<T>, "a diagnostic's code() must be const");
    static_assert(part_is_fine<code_part, T, UsableText>(), "a diagnostic's code must be " MIETTE_DETAIL_TEXT_TYPES);
    static_assert(!severity_part::is_not_const<T>, "a diagnostic's severity() must be const");
    static_assert(part_is_fine<severity_part, T, UsableSeverity>(),
                  "a diagnostic's severity must be a miette::Severity or a std::optional of one");
    static_assert(!help_part::is_not_const<T>, "a diagnostic's help() must be const");
    static_assert(part_is_fine<help_part, T, UsableText>(), "a diagnostic's help must be " MIETTE_DETAIL_TEXT_TYPES);
    static_assert(!url_part::is_not_const<T>, "a diagnostic's url() must be const");
    static_assert(part_is_fine<url_part, T, UsableText>(), "a diagnostic's url must be " MIETTE_DETAIL_TEXT_TYPES);
    static_assert(!source_code_part::is_not_const<T>, "a diagnostic's source_code() must be const");
    static_assert(part_is_fine<source_code_part, T, UsableSource>(),
                  "a diagnostic's source_code must be " MIETTE_DETAIL_SOURCE_TYPES);
    static_assert(!src_part::is_data<T> || has_src<T>() || has_source_code<T>(),
                  "a diagnostic's src must be a miette::SourceCode (a NamedSource, for example)");
    static_assert(!labels_part::is_not_const<T>, "a diagnostic's labels() must be const");
    static_assert(!labels_part::is_data<T>, "a diagnostic's labels must be a member function: labels()");
    static_assert(labels_part::is_data<T> || part_is_fine<labels_part, T, UsableLabels>(),
                  "a diagnostic's labels() must return " MIETTE_DETAIL_LABEL_TYPES);
    static_assert(!fixes_part::is_not_const<T>, "a diagnostic's fixes() must be const");
    static_assert(!fixes_part::is_data<T>, "a diagnostic's fixes must be a member function: fixes()");
    static_assert(fixes_part::is_data<T> || part_is_fine<fixes_part, T, UsableFixes>(),
                  "a diagnostic's fixes() must return " MIETTE_DETAIL_FIX_TYPES);
    static_assert(!related_part::is_not_const<T>, "a diagnostic's related() must be const");
    static_assert(!related_part::is_data<T>, "a diagnostic's related must be a member function: related()");
    static_assert(related_part::is_data<T> || part_is_fine<related_part, T, UsableRelated>(),
                  "a diagnostic's related() must return " MIETTE_DETAIL_RELATED_TYPES);
    static_assert(!diagnostic_source_part::is_not_const<T>, "a diagnostic's diagnostic_source() must be const");
    static_assert(!diagnostic_source_part::is_data<T>,
                  "a diagnostic's diagnostic_source must be a member function: diagnostic_source()");
    static_assert(diagnostic_source_part::is_data<T> || part_is_fine<diagnostic_source_part, T, UsableCause>(),
                  "a diagnostic's diagnostic_source() must return " MIETTE_DETAIL_CAUSE_TYPES);
    static_assert(!exit_code_part::is_not_const<T>, "a diagnostic's exit_code() must be const");
    static_assert(exit_code_part::is_data<T> || part_is_fine<exit_code_part, T, UsableStatus>(),
                  "a diagnostic's exit_code() must return an int or a std::optional of one");
    static_assert(!source_part::is_not_const<T>, "a diagnostic's source() must be const");
    // A data member called `source` is common, and usually something else: a path, or the source code.
    static_assert(source_part::is_data<T> || part_is_fine<source_part, T, UsableCause>(),
                  "a diagnostic's source() must return " MIETTE_DETAIL_CAUSE_TYPES);
    return true;
}

#undef MIETTE_DETAIL_TEXT_TYPES
#undef MIETTE_DETAIL_SOURCE_TYPES
#undef MIETTE_DETAIL_LABEL_TYPES
#undef MIETTE_DETAIL_FIX_TYPES
#undef MIETTE_DETAIL_RELATED_TYPES
#undef MIETTE_DETAIL_CAUSE_TYPES

} // namespace detail

/**
 * @brief Checks at compile time that `T` is a diagnostic and that every member named like a part
 * of one can be used as that part, with an error per member that can't.
 *
 * Only `message()` is required, so a mistake in another part could otherwise go unnoticed. (A
 * misspelled name still does.) Use it after the type's definition:
 *
 * @code
 * static_assert(miette::check_diagnostic<BadVersion>());
 * @endcode
 *
 * @tparam T the type to check.
 * @return true; a type with a mistake doesn't compile.
 */
template <class T>
[[nodiscard]] consteval bool check_diagnostic() {
    return detail::check_diagnostic<T>();
}

/**
 * @brief A base class for diagnostics that prefer virtual functions. Optional: nothing in the
 * library needs it.
 *
 * It is for code that keeps its own hierarchy of errors. A `DiagnosticRef` to the base finds the
 * parts of the derived class.
 */
class MIETTE_EXPORT DiagnosticBase {
public:
    virtual ~DiagnosticBase();

    /** @brief What went wrong. */
    [[nodiscard]] virtual std::string message() const = 0;
    /** @brief The unique code; none by default. */
    [[nodiscard]] virtual std::optional<std::string> code() const;
    /** @brief The severity; `Severity::Error` by default. */
    [[nodiscard]] virtual Severity severity() const;
    /** @brief Advice; none by default. */
    [[nodiscard]] virtual std::optional<std::string> help() const;
    /** @brief Where to read more; none by default. */
    [[nodiscard]] virtual std::optional<std::string> url() const;
    /** @brief The source the labels are in; null by default. */
    [[nodiscard]] virtual const SourceCode* source_code() const;
    /** @brief The labels; none by default. */
    [[nodiscard]] virtual std::vector<LabeledSpan> labels() const;
    /** @brief Changes to the source code that solve the problem; none by default. */
    [[nodiscard]] virtual std::vector<Fix> fixes() const;
    /** @brief References to related diagnostics that this one keeps; none by default. */
    [[nodiscard]] virtual std::vector<DiagnosticRef> related() const;
    /** @brief The cause to show in full, which this diagnostic keeps; none by default. */
    [[nodiscard]] virtual std::optional<DiagnosticRef> diagnostic_source() const;
    /** @brief The cause, which this diagnostic keeps; `diagnostic_source()` by default. */
    [[nodiscard]] virtual std::optional<DiagnosticRef> source() const;
    /** @brief The status a program that ends with this error exits with; none (which means 1) by default. */
    [[nodiscard]] virtual std::optional<int> exit_code() const;

protected:
    DiagnosticBase() = default;
    DiagnosticBase(const DiagnosticBase&) = default;
    DiagnosticBase(DiagnosticBase&&) = default;
    DiagnosticBase& operator=(const DiagnosticBase&) = default;
    DiagnosticBase& operator=(DiagnosticBase&&) = default;
};

} // namespace miette
