/**
 * @file macros.hpp
 * @brief The library's macros: `MIETTE_LABELS`, `MIETTE_CHECK_DIAGNOSTIC`, `MIETTE_DIAGNOSTIC`, `MIETTE_REPORT`,
 * `MIETTE_BAIL` and `MIETTE_ENSURE`; and those of `<result/macros.hpp>`, such as `RESULT_TRY`.
 *
 * The other headers include it. Include it yourself after `import miette;`, since a module can't export macros:
 *
 * @code
 * #include <source_location> // for MIETTE_REPORT, MIETTE_BAIL and MIETTE_ENSURE
 * #include <vector>          // for MIETTE_LABELS
 *
 * import miette;
 * #include <miette/macros.hpp>
 * @endcode
 */
#pragma once

#include <result/macros.hpp>

/**
 * @def MIETTE_CHECK_DIAGNOSTIC(T)
 * @brief Checks at compile time that `T` is a diagnostic and that every member named like a part
 * of one can be used as that part, with an error per member that can't.
 *
 * Only `message()` is required, so a mistake in another part could otherwise go unnoticed. (A
 * misspelled name still does.) Use it after the type's definition:
 *
 * @code
 * MIETTE_CHECK_DIAGNOSTIC(BadVersion);
 * @endcode
 */
#define MIETTE_CHECK_DIAGNOSTIC(...) static_assert(::miette::detail::check_diagnostic<__VA_ARGS__>())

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

/**
 * @def MIETTE_REPORT(options..., format, args...)
 * @brief Rust's `miette!` with options: a `Report` of what `MIETTE_DIAGNOSTIC` makes of the same arguments.
 *
 * @code
 * return miette::Err(MIETTE_REPORT(code = "net::timeout", help = "try again", "no answer from {}", host));
 * @endcode
 *
 * It also takes a single diagnostic, `MIETTE_REPORT(BadVersion{...})`. The report knows where the macro
 * was used.
 */
#define MIETTE_REPORT(...)                                                                                                \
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
 * @brief Rust's `bail!`: returns `Err(MIETTE_REPORT(...))` from the enclosing function.
 */
#define MIETTE_BAIL(...) return ::result::Err(MIETTE_REPORT(__VA_ARGS__))

/**
 * @def MIETTE_ENSURE(condition, options..., format, args...)
 * @brief Rust's `ensure!`: returns `Err(MIETTE_REPORT(...))` from the enclosing function unless the condition
 * holds.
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
