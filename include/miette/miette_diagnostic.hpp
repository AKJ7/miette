/**
 * @file miette_diagnostic.hpp
 * @brief Diagnostics built on the spot: `MietteDiagnostic`, `make_diagnostic` and
 * `MIETTE_DIAGNOSTIC`.
 */
#pragma once

#include <concepts>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "labeled_span.hpp"
#include "source_code.hpp"

namespace miette {

/**
 * @brief A diagnostic whose parts are set at run time.
 *
 * @code
 * auto d = miette::MietteDiagnostic("the version must be a string")
 *              .with_code("cx::manifest::bad_version")
 *              .with_help("quote it: version = \"1.0\"")
 *              .with_label(miette::LabeledSpan::at({34, 3}, "this is a number"));
 * @endcode
 *
 * The `with_` and `and_` functions consume the diagnostic, as in Rust. For one in a variable, write
 * `d = std::move(d).with_help("...")`.
 */
class MIETTE_EXPORT MietteDiagnostic {
public:
    // --- construction ---------------------------------------------------------------------------

    /** @param message what went wrong. */
    explicit MietteDiagnostic(std::string message) noexcept;

    // --- setting the parts ----------------------------------------------------------------------

    /**
     * @brief Sets the code.
     *
     * @param code a unique code, such as `parse::eof` or `E0123`.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic with_code(std::string code) && noexcept;
    /**
     * @brief Sets the severity.
     *
     * @param severity how bad it is.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic with_severity(Severity severity) && noexcept;
    /**
     * @brief Sets the advice.
     *
     * @param help what the reader can do about it.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic with_help(std::string help) && noexcept;
    /**
     * @brief Sets where to read more.
     *
     * @param url the address of a longer explanation.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic with_url(std::string url) && noexcept;

    // --- labels ---------------------------------------------------------------------------------

    /**
     * @brief Sets the only label; the ones before are discarded.
     *
     * @param label the label.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic with_label(LabeledSpan label) &&;
    /**
     * @brief Sets the labels; the ones before are discarded.
     *
     * @param labels the labels.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic with_labels(std::vector<LabeledSpan> labels) && noexcept;
    /**
     * @brief Adds a label after the others.
     *
     * @param label the label.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic and_label(LabeledSpan label) &&;
    /**
     * @brief Adds labels after the others.
     *
     * @param labels the labels.
     * @return the changed diagnostic.
     */
    [[nodiscard]] MietteDiagnostic and_labels(std::vector<LabeledSpan> labels) &&;

    /**
     * @brief Sets the labels to those of a range; the ones before are discarded.
     *
     * @param labels a range of `LabeledSpan`s.
     * @return the changed diagnostic.
     */
    template <std::ranges::input_range R>
        requires(!std::convertible_to<R, std::vector<LabeledSpan>> &&
                 std::convertible_to<std::ranges::range_reference_t<R>, LabeledSpan>)
    [[nodiscard]] MietteDiagnostic with_labels(R&& labels) && {
        return std::move(*this).with_labels(to_vector(labels));
    }

    /**
     * @brief Adds the labels of a range after the others.
     *
     * @param labels a range of `LabeledSpan`s.
     * @return the changed diagnostic.
     */
    template <std::ranges::input_range R>
        requires(!std::convertible_to<R, std::vector<LabeledSpan>> &&
                 std::convertible_to<std::ranges::range_reference_t<R>, LabeledSpan>)
    [[nodiscard]] MietteDiagnostic and_labels(R&& labels) && {
        return std::move(*this).and_labels(to_vector(labels));
    }

    // --- source code ----------------------------------------------------------------------------

    /**
     * @brief Sets the source code the labels are in. Rust's miette can only do this on a `Report`.
     *
     * @param source any `SourceCode`, or text (see `TextSource` for who owns it).
     * @return the changed diagnostic.
     */
    template <::miette::source_code S>
    [[nodiscard]] MietteDiagnostic with_source_code(S&& source) && {
        source_ = detail::share_source(std::forward<S>(source));
        return std::move(*this);
    }

    // --- reading the parts ----------------------------------------------------------------------

    /** @brief What went wrong. */
    [[nodiscard]] const std::string& message() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The code, if it was set. */
    [[nodiscard]] const std::optional<std::string>& code() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The severity, if it was set. Handlers take none as `Severity::Error`. */
    [[nodiscard]] std::optional<Severity> severity() const noexcept;
    /** @brief The advice, if it was set. */
    [[nodiscard]] const std::optional<std::string>& help() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief Where to read more, if it was set. */
    [[nodiscard]] const std::optional<std::string>& url() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The labels, in the order they were added. */
    [[nodiscard]] const std::vector<LabeledSpan>& labels() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The source code, or null. */
    [[nodiscard]] const SourceCode* source_code() const noexcept MIETTE_LIFETIMEBOUND;

    /** @brief Whether every part is the same. Source code is the same when it is the same object. */
    friend bool operator==(const MietteDiagnostic&, const MietteDiagnostic&) = default;

private:
    /** @brief Copies a range of labels. */
    template <class R>
    static std::vector<LabeledSpan> to_vector(R& labels) {
        std::vector<LabeledSpan> result;
        for (auto&& label : labels) {
            result.push_back(std::forward<decltype(label)>(label));
        }
        return result;
    }

    std::string message_;
    std::optional<std::string> code_;
    std::optional<Severity> severity_;
    std::optional<std::string> help_;
    std::optional<std::string> url_;
    std::vector<LabeledSpan> labels_;
    std::shared_ptr<const SourceCode> source_;
};

/**
 * @brief A diagnostic with a formatted message.
 *
 * @code
 * auto d = miette::make_diagnostic("unexpected end of input after `{}`", key).with_code("parse::eof");
 * @endcode
 *
 * @param format a `std::format` string, checked at compile time. For a message that isn't a
 * format string, use `MietteDiagnostic(message)`.
 * @param args the values to format.
 * @return the diagnostic, with only a message.
 */
template <class... Args>
[[nodiscard]] MietteDiagnostic make_diagnostic(std::format_string<Args...> format, Args&&... args) {
    return MietteDiagnostic(std::format(format, std::forward<Args>(args)...));
}

namespace detail {

/** @brief One `name = value` of `MIETTE_DIAGNOSTIC`. */
class MIETTE_EXPORT DiagnosticOption {
public:
    /** @brief `with_code`, `with_help` or `with_url`. */
    using Setter = MietteDiagnostic (MietteDiagnostic::*)(std::string) && noexcept;

    /**
     * @param setter the function that sets the part.
     * @param text the part.
     */
    DiagnosticOption(Setter setter, std::string text) noexcept;
    /** @param severity the severity to set. */
    explicit DiagnosticOption(Severity severity) noexcept;
    /** @param labels the labels to set. */
    explicit DiagnosticOption(std::vector<LabeledSpan> labels) noexcept;

    /** @brief `diagnostic` with this option set. */
    [[nodiscard]] MietteDiagnostic apply(MietteDiagnostic diagnostic) &&;

private:
    Setter setter_ = nullptr;
    std::string text_;
    std::optional<Severity> severity_;
    std::vector<LabeledSpan> labels_;
};

/** @brief The names `MIETTE_DIAGNOSTIC` takes. Assigning to one makes a `DiagnosticOption`. */
namespace options {

/** @brief `code`, `help` or `url`. */
struct TextName {
    DiagnosticOption::Setter setter;
    DiagnosticOption operator=(std::string value) const noexcept { return {setter, std::move(value)}; } // NOLINT
};
/** @brief `severity`. */
struct SeverityName {
    DiagnosticOption operator=(Severity value) const noexcept { return DiagnosticOption(value); } // NOLINT
};
/** @brief `labels`. */
struct LabelsName {
    DiagnosticOption operator=(std::vector<LabeledSpan> value) const noexcept { // NOLINT
        return DiagnosticOption(std::move(value));
    }
};

inline constexpr TextName code{&MietteDiagnostic::with_code};
inline constexpr TextName help{&MietteDiagnostic::with_help};
inline constexpr TextName url{&MietteDiagnostic::with_url};
inline constexpr SeverityName severity{};
inline constexpr LabelsName labels{};

} // namespace options

/** @brief Uses the names, so an option that isn't given is no warning. */
template <class... Names>
constexpr void ignore_unused(const Names&...) noexcept {}

/** @brief Whether `T` is one of the names, passed as an argument by mistake. */
template <class T>
inline constexpr bool is_option_name = std::is_same_v<T, options::TextName> || std::is_same_v<T, options::SeverityName> ||
                                       std::is_same_v<T, options::LabelsName>;

// One overload per number of options: the format string after them must be a parameter of its own,
// for the compiler to check it.
template <class... Args>
[[nodiscard]] MietteDiagnostic build_diagnostic(std::format_string<Args...> format, Args&&... args) {
    static_assert(!(is_option_name<std::remove_cvref_t<Args>> || ...),
                  "MIETTE_DIAGNOSTIC: code, help, url, severity and labels are option names here, so a variable with "
                  "that name can't be an argument; rename it, or use miette::make_diagnostic");
    return make_diagnostic(format, std::forward<Args>(args)...);
}
template <class... Args>
[[nodiscard]] MietteDiagnostic build_diagnostic(DiagnosticOption a, std::format_string<Args...> format, Args&&... args) {
    return std::move(a).apply(build_diagnostic(format, std::forward<Args>(args)...));
}
template <class... Args>
[[nodiscard]] MietteDiagnostic build_diagnostic(DiagnosticOption a, DiagnosticOption b,
                                                std::format_string<Args...> format, Args&&... args) {
    return std::move(b).apply(build_diagnostic(std::move(a), format, std::forward<Args>(args)...));
}
template <class... Args>
[[nodiscard]] MietteDiagnostic build_diagnostic(DiagnosticOption a, DiagnosticOption b, DiagnosticOption c,
                                                std::format_string<Args...> format, Args&&... args) {
    return std::move(c).apply(build_diagnostic(std::move(a), std::move(b), format, std::forward<Args>(args)...));
}
template <class... Args>
[[nodiscard]] MietteDiagnostic build_diagnostic(DiagnosticOption a, DiagnosticOption b, DiagnosticOption c,
                                                DiagnosticOption d, std::format_string<Args...> format, Args&&... args) {
    return std::move(d).apply(
        build_diagnostic(std::move(a), std::move(b), std::move(c), format, std::forward<Args>(args)...));
}
template <class... Args>
[[nodiscard]] MietteDiagnostic build_diagnostic(DiagnosticOption a, DiagnosticOption b, DiagnosticOption c,
                                                DiagnosticOption d, DiagnosticOption e,
                                                std::format_string<Args...> format, Args&&... args) {
    return std::move(e).apply(
        build_diagnostic(std::move(a), std::move(b), std::move(c), std::move(d), format, std::forward<Args>(args)...));
}

} // namespace detail
} // namespace miette

/**
 * @def MIETTE_DIAGNOSTIC(options..., format, args...)
 * @brief Rust's `diagnostic!`: a `MietteDiagnostic` with a formatted message, and its other parts
 * as `name = value` before the format string.
 *
 * @code
 * auto d = MIETTE_DIAGNOSTIC(code = "parse::eof", help = "add a `]`",
 *                            "unexpected end of input after `{}`", key);
 * @endcode
 *
 * The names are `code`, `help`, `url`, `severity` and `labels` (`labels = {label1, label2}`), each
 * at most once. The format string is checked at compile time. Inside the macro these five names
 * mean the options, so a variable called `code` can't be an argument: use `make_diagnostic` and the
 * `with_` functions there. It can only be used inside a function.
 */
#define MIETTE_DIAGNOSTIC(...)                                                                                            \
    [&]() -> ::miette::MietteDiagnostic {                                                                                 \
        using ::miette::detail::options::code;                                                                            \
        using ::miette::detail::options::help;                                                                            \
        using ::miette::detail::options::labels;                                                                          \
        using ::miette::detail::options::severity;                                                                        \
        using ::miette::detail::options::url;                                                                             \
        ::miette::detail::ignore_unused(code, help, labels, severity, url);                                               \
        return ::miette::detail::build_diagnostic(__VA_ARGS__);                                                           \
    }()
