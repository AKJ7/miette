/**
 * @file macros.hpp
 * @brief The library's macros: `MIETTE_LABELS`, `MIETTE_BAIL` and `MIETTE_ENSURE`; and those of
 * `<result/macros.hpp>`, such as `RESULT_TRY`.
 *
 * The other headers include it. Include it yourself after `import miette;`, since a module can't export macros:
 *
 * @code
 * #include <source_location> // for MIETTE_BAIL and MIETTE_ENSURE
 * #include <vector>          // for MIETTE_LABELS
 *
 * import miette;
 * #include <miette/macros.hpp>
 * @endcode
 */
#pragma once

#include <result/macros.hpp>

/**
 * @def MIETTE_LABELS(members...)
 * @brief In a diagnostic type, defines `labels()` to return the listed members.
 *
 * Each is a `miette::Label<"text">`, a `LabeledSpan` or a `SourceSpan` (underlined without a text),
 * or a `std::optional` or a range of them.
 *
 * @code
 * struct Duplicate {
 *     miette::NamedSource src;
 *     miette::Label<"first defined here"> first;
 *     miette::Label<"and again here"> second;
 *     MIETTE_LABELS(first, second)
 *
 *     std::string message() const { return "duplicate key"; }
 * };
 * @endcode
 */
#define MIETTE_LABELS(...)                                                                                                \
    [[nodiscard]] ::std::vector<::miette::LabeledSpan> labels() const {                                                   \
        return ::miette::detail::collect_labels(__VA_ARGS__);                                                             \
    }

/** @brief The report of `MIETTE_BAIL` and `MIETTE_ENSURE`, which knows where the macro is. */
#define MIETTE_DETAIL_REPORT(...)                                                                                         \
    [&](::std::source_location miette_location) -> ::miette::Report {                                                     \
        using ::miette::detail::options::code;                                                                            \
        using ::miette::detail::options::help;                                                                            \
        using ::miette::detail::options::labels;                                                                          \
        using ::miette::detail::options::severity;                                                                        \
        using ::miette::detail::options::url;                                                                             \
        ::miette::detail::ignore_unused(code, help, labels, severity, url);                                               \
        return ::miette::Report(::miette::detail::report_arguments::build_diagnostic(__VA_ARGS__), miette_location);      \
    }(::std::source_location::current())

/**
 * @def MIETTE_BAIL(options..., format, args...)
 * @brief Rust's `bail!`: returns an `Err` with a new `Report` from the enclosing function.
 *
 * The options are `code`, `help`, `url`, `severity` and `labels`, each as `name = value`, in any order. The format string is
 * checked at compile time. It also takes a single diagnostic, `MIETTE_BAIL(BadVersion{...})`.
 *
 * @code
 * MIETTE_BAIL(code = "net::timeout", help = "try again", "no answer from {}", host);
 * @endcode
 *
 * Inside the macro those five names are the options, so a variable with such a name can't be an argument;
 * `return miette::Err(miette::report(...))` doesn't have that limit.
 */
#define MIETTE_BAIL(...) return ::result::Err(MIETTE_DETAIL_REPORT(__VA_ARGS__))

/**
 * @def MIETTE_ENSURE(condition, options..., format, args...)
 * @brief Rust's `ensure!`: does what `MIETTE_BAIL` does unless the condition holds.
 *
 * @code
 * MIETTE_ENSURE(port < 65536, code = "config::port", "port {} is out of range", port);
 * @endcode
 */
#define MIETTE_ENSURE(condition, ...)                                                                                     \
    do {                                                                                                                  \
        if (!(condition)) {                                                                                               \
            MIETTE_BAIL(__VA_ARGS__);                                                                                     \
        }                                                                                                                 \
    } while (false)
