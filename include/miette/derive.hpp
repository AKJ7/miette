/**
 * @file derive.hpp
 * @brief Diagnostics from annotations: Rust's `#[derive(Diagnostic)]`, with the reflection of C++26.
 *
 * @code
 * namespace derive = miette::derive;
 *
 * struct [[=derive::diagnostic{.code = "manifest::unknown_key", .help = "remove it, or check the spelling"}]]
 *        [[=derive::message("unknown key `{key}`")]]
 * UnknownKey {
 *     std::string key;
 *     [[=derive::source_code]] miette::NamedSource src;
 *     [[=derive::label("`{key}` is here")]] miette::SourceSpan span;
 * };
 * @endcode
 *
 * | Annotation of the type        | Rust                                                         |
 * | ----------------------------- | ------------------------------------------------------------ |
 * | `diagnostic{...}`             | `#[diagnostic(code(...), help("..."), url("..."), severity(...))]` |
 * | `message("...")`              | `#[error("...")]`                                            |
 * | `transparent`                 | `#[error(transparent)] #[diagnostic(transparent)]`           |
 *
 * | Annotation of a member        | Rust                       | The member                                     |
 * | ----------------------------- | -------------------------- | ---------------------------------------------- |
 * | `label("...")`, `label()`     | `#[label("...")]`          | a span, or an optional or a range of spans     |
 * | `label(primary, "...")`       | `#[label(primary, "...")]` | the same                                       |
 * | `source_code`                 | `#[source_code]`           | a `SourceCode`, or a pointer to one            |
 * | `help`, `severity`            | `#[help]`                  | the part, or an optional one                   |
 * | `related`                     | `#[related]`               | a range of diagnostics                         |
 * | `diagnostic_source`, `source` | the same                   | a diagnostic, or a pointer or an optional one  |
 *
 * The texts of messages, labels, help and URLs can name members: `{name}`, or `{name:spec}` with what `std::format`
 * takes. A wrong name is a compile error. What isn't annotated is found by name as in every diagnostic, but only as a
 * member function or a `static` data member.
 *
 * It needs a compiler with reflection, such as GCC 16 with `-std=c++26 -freflection`. With others the header is empty,
 * and `MIETTE_HAS_DERIVE` is 0. `<miette/miette.hpp>` doesn't include it.
 */
#pragma once

#include "detail/config.hpp"
#include "diagnostic.hpp"

/**
 * @def MIETTE_HAS_DERIVE
 * @brief 1 when the compiler has what `<miette/derive.hpp>` needs, or else 0.
 */
#if defined(__cpp_impl_reflection) && defined(__cpp_expansion_statements) && defined(__cpp_lib_reflection)
#define MIETTE_HAS_DERIVE 1
#else
#define MIETTE_HAS_DERIVE 0
#endif

#if MIETTE_HAS_DERIVE

#include <cstddef>
#include <format>
#include <meta>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "fix.hpp"
#include "labeled_span.hpp"
#include "source_code.hpp"

namespace miette {

// --- annotations --------------------------------------------------------------------------------

/** @brief The annotations of `<miette/derive.hpp>`. */
namespace derive {

/** @brief A string literal in an annotation. */
struct Text {
    const char* data = nullptr; ///< Null for none.

    /** @brief No text. */
    consteval Text() = default;
    /** @param literal a string literal. */
    consteval Text(const char* literal) : data(std::define_static_string(std::string_view(literal))) {}
};

/** @brief Annotates a type with the parts that are the same for every object. */
struct diagnostic {
    Text code{};                         ///< The unique code.
    Text help{};                         ///< Advice, which can name members.
    Text url{};                          ///< Where to read more. It can name members; `{code}` is the code.
    Severity severity = Severity::Error; ///< The severity.
    int exit_code = 1;                   ///< The status a program that ends with this error exits with.
};

/** @brief Annotates a type with its message. */
struct message {
    Text text; ///< It can name members.

    /** @param literal the message, such as "unknown key `{key}`". */
    consteval explicit message(const char* literal) : text(literal) {}
};

/** @brief The type of `primary`. */
struct Primary {};
/** @brief For `label`: the label to show the position of. */
inline constexpr Primary primary{};

/** @brief Annotates a member that is a label. A label with a text of its own keeps it. */
struct label {
    Text text{};             ///< It can name members.
    bool is_primary = false; ///< Whether it is the primary label.

    /** @brief A label without a text. */
    consteval label() = default;
    /** @param literal the text. */
    consteval explicit label(const char* literal) : text(literal) {}
    /** @brief The primary label, without a text. */
    consteval explicit label(Primary /*primary*/) : is_primary(true) {}
    /** @brief The primary label. */
    consteval label(Primary /*primary*/, const char* literal) : text(literal), is_primary(true) {}
};

/** @brief The type of the annotations without a value. */
template <int>
struct Tag {};

inline constexpr Tag<0> source_code{};       ///< The member is the source the labels are in.
inline constexpr Tag<1> related{};           ///< The member has the related diagnostics.
inline constexpr Tag<2> diagnostic_source{}; ///< The member is the cause, to be shown in full.
inline constexpr Tag<3> source{};            ///< The member is the cause.
inline constexpr Tag<4> help{};              ///< The member is the advice.
inline constexpr Tag<5> severity{};          ///< The member is the severity.
/** @brief The type has a single member, a diagnostic, and all of its parts. A pointer mustn't be null. */
inline constexpr Tag<6> transparent{};

} // namespace derive

/** @cond MIETTE_INTERNAL */
namespace detail::derive {

namespace annotations = ::miette::derive;

// --- finding annotations ------------------------------------------------------------------------

/** @brief The annotation of the type `A` of a type or a member, or nothing. */
template <class A>
consteval std::optional<A> annotation(std::meta::info entity) {
    const auto found = std::meta::annotations_of_with_type(entity, ^^A);
    if (found.size() > 1) {
        throw std::meta::exception("the annotation `" + std::string(std::meta::display_string_of(^^A)) + "` is there twice",
                                   entity);
    }
    return found.empty() ? std::optional<A>() : std::optional<A>(std::meta::extract<A>(found.front()));
}

/** @brief The members of a type, those of its bases first. */
consteval std::vector<std::meta::info> members_of(std::meta::info type) {
    constexpr auto everything = std::meta::access_context::unchecked();
    std::vector<std::meta::info> members;
    for (const std::meta::info base : std::meta::bases_of(type, everything)) {
        const auto inherited = members_of(std::meta::type_of(base));
        members.insert(members.end(), inherited.begin(), inherited.end());
    }
    const auto own = std::meta::nonstatic_data_members_of(type, everything);
    members.insert(members.end(), own.begin(), own.end());
    return members;
}

/** @brief The members with an annotation of the type `A`. */
template <class A>
consteval std::vector<std::meta::info> members_with(std::meta::info type) {
    std::vector<std::meta::info> result;
    for (const std::meta::info member : members_of(type)) {
        if (annotation<A>(member).has_value()) {
            result.push_back(member);
        }
    }
    return result;
}

/** @brief Whether exactly one member has the annotation; more are an error. */
template <class T, class A>
consteval bool has_member() {
    const std::size_t count = members_with<A>(^^T).size();
    if (count > 1) {
        throw std::meta::exception("only one member can be the same part of a diagnostic", ^^T);
    }
    return count == 1;
}

/** @brief The value of the member with the annotation. */
template <class A, class T>
constexpr const auto& member_with(const T& object) {
    constexpr std::meta::info member = members_with<A>(^^T).front();
    return object.[:member:];
}

using SourceCodeTag = std::remove_const_t<decltype(annotations::source_code)>;
using RelatedTag = std::remove_const_t<decltype(annotations::related)>;
using DiagnosticSourceTag = std::remove_const_t<decltype(annotations::diagnostic_source)>;
using SourceTag = std::remove_const_t<decltype(annotations::source)>;
using HelpTag = std::remove_const_t<decltype(annotations::help)>;
using SeverityTag = std::remove_const_t<decltype(annotations::severity)>;
using TransparentTag = std::remove_const_t<decltype(annotations::transparent)>;

/** @brief Whether a member has any annotation of a part. */
template <class T>
consteval bool has_annotated_member() {
    return !members_with<annotations::label>(^^T).empty() || has_member<T, SourceCodeTag>() || has_member<T, RelatedTag>() ||
           has_member<T, DiagnosticSourceTag>() || has_member<T, SourceTag>() || has_member<T, HelpTag>() ||
           has_member<T, SeverityTag>();
}

/** @brief Whether a type is annotated as one that passes on the parts of its member. */
template <class T>
consteval bool is_transparent() {
    if constexpr (std::is_class_v<T> && requires { sizeof(T); }) {
        return annotation<TransparentTag>(^^T).has_value();
    } else {
        return false;
    }
}

/** @brief Whether a type has annotations, other than `transparent`. */
template <class T>
consteval bool is_annotated() {
    if constexpr (std::is_class_v<T> && requires { sizeof(T); }) {
        return !is_transparent<T>() && (annotation<annotations::diagnostic>(^^T).has_value() ||
                                        annotation<annotations::message>(^^T).has_value() || has_annotated_member<T>());
    } else {
        return false;
    }
}

// --- texts that name members --------------------------------------------------------------------

/** @brief Formats members. */
template <class T, const char* Format, std::meta::info... Members>
std::string format_members(const T& object) {
    return std::format(Format, object.[:Members:]...);
}

/**
 * @brief Finds the members a text names.
 *
 * @param text the text, such as "unknown key `{key}`".
 * @param code what `{code}` stands for when there is no such member, or null.
 * @return the `format_members` with those members.
 */
template <class T>
consteval auto formatter_of(const char* text, const char* code = nullptr) -> std::string (*)(const T&) {
    const std::string_view in(text);
    const std::vector<std::meta::info> members = members_of(^^T);
    std::string format;
    std::vector<std::meta::info> arguments;
    for (std::size_t i = 0; i < in.size(); ++i) {
        format += in[i];
        if (in[i] != '{') {
            continue;
        }
        if (in.substr(i + 1).starts_with('{')) {
            format += in[++i];
            continue;
        }
        const std::size_t end = in.find_first_of(":}", i + 1);
        if (end == std::string_view::npos) {
            throw std::meta::exception("a `{` isn't closed in \"" + std::string(in) + '"', ^^T);
        }
        const std::string_view name = in.substr(i + 1, end - i - 1);
        bool found = false;
        for (const std::meta::info member : members) {
            if (std::meta::has_identifier(member) && std::meta::identifier_of(member) == name) {
                arguments.push_back(std::meta::reflect_constant(member));
                found = true;
                break;
            }
        }
        if (!found && name == "code" && code != nullptr && in[end] == '}') {
            format.pop_back();
            for (const char c : std::string_view(code)) {
                format.append(c == '{' || c == '}' ? 2 : 1, c);
            }
            i = end;
            continue;
        }
        if (!found) {
            throw std::meta::exception("`" + std::string(std::meta::display_string_of(^^T)) + "` has no member `" +
                                           std::string(name) + "`, which \"" + std::string(in) + "\" names",
                                       ^^T);
        }
        i = end - 1;
    }
    std::vector<std::meta::info> parameters{^^T, std::meta::reflect_constant(std::define_static_string(format))};
    parameters.insert(parameters.end(), arguments.begin(), arguments.end());
    return std::meta::extract<std::string (*)(const T&)>(std::meta::substitute(^^format_members, parameters));
}

// --- labels -------------------------------------------------------------------------------------

/** @brief Appends what is in a member that is annotated as a label. */
template <label_values V>
void append_annotated(std::vector<LabeledSpan>& labels, const V& value, const std::optional<std::string>& text, bool primary) {
    if constexpr (std::is_convertible_v<const V&, LabeledSpan>) {
        LabeledSpan label = value;
        if (!label.label().has_value()) {
            label.set_label(text);
        }
        const bool is_primary = primary || label.primary();
        labels.push_back(std::move(label).set_primary(is_primary));
    } else if constexpr (std::is_base_of_v<SourceSpan, V>) {
        labels.push_back(LabeledSpan::new_with_span(text, value).set_primary(primary));
    } else if constexpr (optional_like<V>) {
        if (value.has_value()) {
            append_annotated(labels, *value, text, primary);
        }
    } else {
        for (const auto& item : value) {
            append_annotated(labels, item, text, primary);
        }
    }
}

/** @brief The labels of the annotated members. */
template <class T>
std::vector<LabeledSpan> labels_of(const T& object) {
    std::vector<LabeledSpan> labels;
    template for (constexpr std::meta::info member :
                  std::define_static_array(members_with<annotations::label>(^^T))) {
        static_assert(label_values<decltype((object.[:member:]))>,
                      "a member annotated with `label` must be a miette::SourceSpan or a miette::LabeledSpan, or an optional "
                      "or a range of them");
        constexpr annotations::label label = *annotation<annotations::label>(member);
        std::optional<std::string> text;
        if constexpr (label.text.data != nullptr) {
            static constexpr auto format = formatter_of<T>(label.text.data);
            text = format(object);
        }
        append_annotated(labels, object.[:member:], text, label.is_primary);
    }
    return labels;
}

// --- parts --------------------------------------------------------------------------------------

/** @brief The annotation `diagnostic` of a type, or an empty one. */
template <class T>
inline constexpr annotations::diagnostic options = annotation<annotations::diagnostic>(^^T).value_or(annotations::diagnostic{});

/** @brief Whether the parts are there as annotations. The others are found by name. */
template <class T>
struct Annotated {
    static constexpr bool message = annotation<annotations::message>(^^T).has_value();
    static constexpr bool code = options<T>.code.data != nullptr;
    static constexpr bool help = options<T>.help.data != nullptr || has_member<T, HelpTag>();
    static constexpr bool url = options<T>.url.data != nullptr;
    static constexpr bool severity = options<T>.severity != Severity::Error || has_member<T, SeverityTag>();
    static constexpr bool exit_code = options<T>.exit_code != 1;
    static constexpr bool source_code = has_member<T, SourceCodeTag>();
    static constexpr bool labels = !members_with<annotations::label>(^^T).empty();
    static constexpr bool fixes = false; // only by name
    static constexpr bool related = has_member<T, RelatedTag>();
    static constexpr bool diagnostic_source = has_member<T, DiagnosticSourceTag>();
    static constexpr bool source = has_member<T, SourceTag>();
};

/** @brief The diagnostic in a transparent one. */
template <class T>
DiagnosticRef transparent_member(const T& object) {
    static_assert(members_of(^^T).size() == 1, "a type annotated with `transparent` must have one member");
    constexpr std::meta::info member = members_of(^^T).front();
    static_assert(diagnostic_ref<decltype((object.[:member:]))>,
                  "the member of a type annotated with `transparent` must be a diagnostic, or a pointer to one");
    return to_ref(object.[:member:]).value();
}

} // namespace detail::derive

/** @brief The parts of an annotated type. */
template <class T>
    requires(detail::derive::is_annotated<T>())
struct diagnostic_traits<T> {
private:
    using Has = detail::derive::Annotated<T>;

public:
    static std::string message(const T& d)
        requires(Has::message)
    {
        static constexpr auto format =
            detail::derive::formatter_of<T>(detail::derive::annotation<derive::message>(^^T)->text.data);
        return format(d);
    }
    static std::string_view code(const T& /*d*/)
        requires(Has::code)
    {
        return detail::derive::options<T>.code.data;
    }
    static std::optional<std::string> help(const T& d)
        requires(Has::help)
    {
        if constexpr (detail::derive::has_member<T, detail::derive::HelpTag>()) {
            // The member is an optional one, perhaps; then there is the text for every object.
            if (auto own = detail::to_text(detail::derive::member_with<detail::derive::HelpTag>(d))) {
                return own;
            }
        }
        if constexpr (detail::derive::options<T>.help.data != nullptr) {
            static constexpr auto format = detail::derive::formatter_of<T>(detail::derive::options<T>.help.data);
            return format(d);
        } else {
            return std::nullopt;
        }
    }
    static std::string url(const T& d)
        requires(Has::url)
    {
        static constexpr auto format =
            detail::derive::formatter_of<T>(detail::derive::options<T>.url.data, detail::derive::options<T>.code.data);
        return format(d);
    }
    static std::optional<Severity> severity(const T& d)
        requires(Has::severity)
    {
        std::optional<Severity> severity;
        if constexpr (detail::derive::has_member<T, detail::derive::SeverityTag>()) {
            severity = detail::derive::member_with<detail::derive::SeverityTag>(d);
        }
        return severity.has_value() ? severity : detail::derive::options<T>.severity;
    }
    static int exit_code(const T& /*d*/)
        requires(Has::exit_code)
    {
        return detail::derive::options<T>.exit_code;
    }
    static const auto& source_code(const T& d)
        requires(Has::source_code)
    {
        return detail::derive::member_with<detail::derive::SourceCodeTag>(d);
    }
    static std::vector<LabeledSpan> labels(const T& d)
        requires(Has::labels)
    {
        return detail::derive::labels_of(d);
    }
    static const auto& related(const T& d)
        requires(Has::related)
    {
        return detail::derive::member_with<detail::derive::RelatedTag>(d);
    }
    static const auto& diagnostic_source(const T& d)
        requires(Has::diagnostic_source)
    {
        return detail::derive::member_with<detail::derive::DiagnosticSourceTag>(d);
    }
    static const auto& source(const T& d)
        requires(Has::source)
    {
        return detail::derive::member_with<detail::derive::SourceTag>(d);
    }

// What isn't annotated: a member function, or a static data member.
#define MIETTE_DETAIL_BY_NAME(name)                                                                                       \
    static decltype(auto) name(const T& d)                                                                                \
        requires(!Has::name && requires { d.name(); })                                                                    \
    {                                                                                                                     \
        return d.name();                                                                                                  \
    }                                                                                                                     \
    static const auto& name(const T& d)                                                                                   \
        requires(!Has::name && !requires { d.name(); } && requires { requires std::is_object_v<decltype(T::name)>; } &&   \
                 requires { requires !std::is_member_pointer_v<decltype(&T::name)>; })                                    \
    {                                                                                                                     \
        static_cast<void>(d);                                                                                             \
        return T::name;                                                                                                   \
    }

    MIETTE_DETAIL_BY_NAME(message)
    MIETTE_DETAIL_BY_NAME(code)
    MIETTE_DETAIL_BY_NAME(help)
    MIETTE_DETAIL_BY_NAME(url)
    MIETTE_DETAIL_BY_NAME(severity)
    MIETTE_DETAIL_BY_NAME(exit_code)
    MIETTE_DETAIL_BY_NAME(source_code)
    MIETTE_DETAIL_BY_NAME(labels)
    MIETTE_DETAIL_BY_NAME(fixes)
    MIETTE_DETAIL_BY_NAME(related)
    MIETTE_DETAIL_BY_NAME(diagnostic_source)
    MIETTE_DETAIL_BY_NAME(source)

#undef MIETTE_DETAIL_BY_NAME
};

/** @brief The parts of a type annotated with `transparent`: those of its member. */
template <class T>
    requires(detail::derive::is_transparent<T>())
struct diagnostic_traits<T> {
private:
    static DiagnosticRef inner(const T& d) { return detail::derive::transparent_member(d); }

public:
    static std::string message(const T& d) { return inner(d).message(); }
    static std::optional<std::string> code(const T& d) { return inner(d).code(); }
    static Severity severity(const T& d) { return inner(d).severity(); }
    static std::optional<std::string> help(const T& d) { return inner(d).help(); }
    static std::optional<std::string> url(const T& d) { return inner(d).url(); }
    static const SourceCode* source_code(const T& d) { return inner(d).source_code(); }
    static std::vector<LabeledSpan> labels(const T& d) { return inner(d).labels(); }
    static std::vector<Fix> fixes(const T& d) { return inner(d).fixes(); }
    template <class F>
    static void for_each_related(const T& d, F&& f) {
        inner(d).for_each_related(f);
    }
    static std::optional<DiagnosticRef> diagnostic_source(const T& d) { return inner(d).diagnostic_source(); }
    static std::optional<DiagnosticRef> source(const T& d) { return inner(d).source(); }
    static std::optional<int> exit_code(const T& d) { return inner(d).exit_code(); }
};

namespace detail::derive {

/** @brief Whether a type has a message and nothing else: Rust's `thiserror` without miette. */
template <class T>
consteval bool is_only_message() {
    if constexpr (is_annotated<T>()) {
        return Annotated<T>::message && !has_code<T>() && !has_help<T>() && !has_url<T>() && !has_severity<T>() &&
               !has_source_code<T>() && !has_labels<T>() && !has_fixes<T>() && !has_related<T>() && !has_diagnostic_source<T>() &&
               !has_source<T>() && !has_exit_code<T>();
    } else {
        return false;
    }
}

} // namespace detail::derive
/** @endcond */

} // namespace miette

/** @cond MIETTE_STD_SPECIALIZATIONS */

/**
 * @brief Formats a type that has an annotated message and no other part. Others can't be formatted, because `result`
 * would take them for a plain text and drop the other parts.
 */
template <class T>
    requires(miette::detail::derive::is_only_message<T>())
struct std::formatter<T, char> : std::formatter<std::string_view, char> {
    /** @brief Writes the message. */
    template <class Context>
    auto format(const T& error, Context& ctx) const {
        return std::formatter<std::string_view, char>::format(miette::diagnostic_traits<T>::message(error), ctx);
    }
};

/** @endcond */

#endif
