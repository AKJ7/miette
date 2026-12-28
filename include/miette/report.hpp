/**
 * @file report.hpp
 * @brief `Report`, which owns a diagnostic of any type and is what functions return; `Result`; and
 * `report`, `MIETTE_BAIL` and `MIETTE_ENSURE` to make one.
 *
 * @code
 * miette::Result<Manifest> parse(std::string_view text) {
 *     RESULT_TRY_ASSIGN(auto table, parse_toml(text));        // any diagnostic becomes a Report
 *     MIETTE_ENSURE(table.has("package"), code = "manifest::no_package", "there is no [package]");
 *     return miette::Ok(Manifest(table));
 * }
 *
 * miette::Result<Manifest> load(const std::filesystem::path& path) {
 *     RESULT_TRY_ASSIGN(auto text, read_file(path));          // a std::error_code too
 *     return parse(text).map_err([&](miette::Report r) {
 *         return std::move(r)
 *             .with_source_code(miette::NamedSource(path.string(), text))
 *             .wrap_err(std::format("failed to load `{}`", path.string()));
 *     });
 * }
 * @endcode
 */
#pragma once

#include <cassert>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <miette/export.hpp>
#include <result/error.hpp>
#include <result/macros.hpp>
#include <result/result.hpp>

#include "detail/config.hpp"
#include "diagnostic.hpp"
#include "fix.hpp"
#include "labeled_span.hpp"
#include "macros.hpp"
#include "miette_diagnostic.hpp"
#include "report_handler.hpp"
#include "source_code.hpp"

namespace miette {

using result::Err;
using result::Ok;

namespace detail {

// --- what a report points to --------------------------------------------------------------------

/** @brief What a `Report` owns: a diagnostic, or a wrapper around another node. */
class MIETTE_EXPORT ReportNode {
public:
    /** @param location where the report was made; `line() == 0` when that isn't known. */
    explicit ReportNode(std::source_location location) noexcept : location_(location) {}
    ReportNode(const ReportNode&) = delete;
    ReportNode& operator=(const ReportNode&) = delete;
    virtual ~ReportNode();

    /** @brief The diagnostic. */
    [[nodiscard]] virtual DiagnosticRef diagnostic() const noexcept = 0;
    /** @brief The original whose `TypeTag` is `tag`, in this node or the ones it wraps; or null. */
    [[nodiscard]] virtual void* find(const void* tag) noexcept = 0;
    /** @brief Where the report was made. */
    [[nodiscard]] std::source_location location() const noexcept { return location_; }

    /** @brief What prints the report; null only until a `Report` owns the node. */
    [[nodiscard]] const std::shared_ptr<ReportHandler>& handler() const noexcept { return handler_; }
    /** @brief Sets what prints the report. */
    void set_handler(std::shared_ptr<ReportHandler> handler) noexcept { handler_ = std::move(handler); }
    /** @brief Where the report was made, if that was captured, or null. */
    [[nodiscard]] const std::shared_ptr<const Backtrace>& backtrace() const noexcept { return backtrace_; }
    /** @brief Sets where the report was made. */
    void set_backtrace(std::shared_ptr<const Backtrace> backtrace) noexcept { backtrace_ = std::move(backtrace); }

private:
    std::source_location location_;
    std::shared_ptr<ReportHandler> handler_;     ///< Shared by a node and its wrappers.
    std::shared_ptr<const Backtrace> backtrace_; ///< The same.
};

/** @brief A diagnostic. */
template <class D>
class DiagnosticNode final : public ReportNode {
public:
    template <class Arg>
    DiagnosticNode(Arg&& diagnostic, std::source_location location)
        : ReportNode(location), diagnostic_(std::forward<Arg>(diagnostic)) {}

    [[nodiscard]] DiagnosticRef diagnostic() const noexcept override { return diagnostic_; }
    [[nodiscard]] void* find(const void* tag) noexcept override {
        return tag == TypeTag<D>::get() ? static_cast<void*>(std::addressof(diagnostic_)) : nullptr;
    }

private:
    D diagnostic_;
};

/** @brief An error that isn't a diagnostic, with the message and the code it was described with. */
template <class E>
class DescribedNode final : public ReportNode {
public:
    DescribedNode(E original, std::string message, std::optional<std::string> code)
        : ReportNode(std::source_location()), description_(std::move(message)), original_(std::move(original)) {
        if (code.has_value()) {
            description_ = std::move(description_).with_code(*std::move(code));
        }
    }

    [[nodiscard]] DiagnosticRef diagnostic() const noexcept override { return description_; }
    [[nodiscard]] void* find(const void* tag) noexcept override {
        return tag == TypeTag<E>::get() ? static_cast<void*>(std::addressof(original_)) : nullptr;
    }

private:
    MietteDiagnostic description_;
    E original_;
};

/** @brief One message of a `result::BasicError`, whose cause is the next one. */
class MIETTE_EXPORT ErrorMessage {
public:
    /** @param text a copy of the message: the error can be changed, with `Report::downcast_mut`. */
    explicit ErrorMessage(std::string text) noexcept : text_(std::move(text)) {}

    [[nodiscard]] const std::string& message() const noexcept { return text_; }
    [[nodiscard]] std::optional<DiagnosticRef> source() const noexcept;
    [[nodiscard]] const std::vector<ErrorMessage>& related() const noexcept { return notes_; }

    /**
     * @brief The messages of an error, each linked to the next.
     *
     * @param chain the messages, outermost first.
     * @param notes the error's notes, which become related diagnostics of the first message.
     */
    [[nodiscard]] static std::vector<ErrorMessage> link(std::span<const std::string> chain,
                                                        std::span<const std::string> notes);

private:
    std::string text_;
    const ErrorMessage* next_ = nullptr; ///< In the same vector, which is never changed.
    std::vector<ErrorMessage> notes_;
};

/** @brief A `result::BasicError`. */
template <class Kind>
class ErrorNode final : public ReportNode {
public:
    explicit ErrorNode(result::BasicError<Kind> error)
        : ReportNode(error.location()), error_(std::move(error)),
          messages_(ErrorMessage::link(error_.chain(), error_.notes())) {}

    [[nodiscard]] DiagnosticRef diagnostic() const noexcept override { return messages_.front(); }
    [[nodiscard]] void* find(const void* tag) noexcept override {
        return tag == TypeTag<result::BasicError<Kind>>::get() ? static_cast<void*>(std::addressof(error_)) : nullptr;
    }

private:
    result::BasicError<Kind> error_;
    std::vector<ErrorMessage> messages_;
};

/**
 * @brief Whether a `Report` can be made from a `T` and keep it as it is. That it is a diagnostic comes before whether it can be
 * moved, which for a `testing::Matcher<const Report&>` depends on this concept.
 */
template <class T>
concept reportable = !std::same_as<T, Report> && !std::same_as<T, DiagnosticRef> && !result::detail::is_basic_error_v<T> &&
                     std::is_object_v<T> && ::miette::diagnostic<T> && std::is_move_constructible_v<T>;

/** @brief A format string, checked at compile time, and where it is. */
template <class... Args>
struct LocatedFormat {
    std::format_string<Args...> format;
    std::source_location location;

    template <class S>
        requires std::convertible_to<const S&, std::string_view>
    consteval LocatedFormat(const S& text, // NOLINT(google-explicit-constructor)
                            std::source_location where = std::source_location::current())
        : format(text), location(where) {}
};

} // namespace detail

// --- chains -------------------------------------------------------------------------------------

/**
 * @brief A diagnostic and its causes, outermost first: a range of `DiagnosticRef`.
 *
 * @code
 * for (miette::DiagnosticRef d : report.chain()) std::cerr << d.message() << '\n';
 * @endcode
 */
class Chain {
public:
    /** @brief Goes from a diagnostic to its `source()`. */
    class Iterator {
    public:
        using value_type = DiagnosticRef;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::input_iterator_tag;

        /** @param current the diagnostic it is at. */
        explicit Iterator(DiagnosticRef current) noexcept : current_(current) {}

        /** @brief The diagnostic it is at. */
        [[nodiscard]] DiagnosticRef operator*() const noexcept { return *current_; }
        /** @brief Goes to the cause. */
        Iterator& operator++() {
            current_ = current_->source();
            return *this;
        }
        /** @copydoc operator++() */
        void operator++(int) { ++*this; }
        /** @brief Whether the last diagnostic had no cause. */
        [[nodiscard]] friend bool operator==(const Iterator& it, std::default_sentinel_t) noexcept {
            return !it.current_.has_value();
        }

    private:
        std::optional<DiagnosticRef> current_;
    };

    /** @param first the outermost diagnostic, which must outlive the chain. */
    explicit Chain(DiagnosticRef first) noexcept : first_(first) {}

    /** @brief At the outermost diagnostic. */
    [[nodiscard]] Iterator begin() const noexcept { return Iterator(first_); }
    /** @brief After the innermost. */
    [[nodiscard]] static std::default_sentinel_t end() noexcept { return {}; }

private:
    DiagnosticRef first_;
};

// --- reports ------------------------------------------------------------------------------------

/**
 * @brief Owns a diagnostic of any type: Rust's `miette::Report`.
 *
 * Every diagnostic converts to it, and so do `result::Error` and (in `RESULT_TRY`, `map_err` with
 * `into_diagnostic` and the like) every other error that can describe itself: see
 * `<miette/interop.hpp>`. It is one pointer, so a `miette::Result<int>` is two words and nothing is
 * allocated until something goes wrong. It can be moved but not copied, as a diagnostic may be.
 *
 * It has the parts of the diagnostic in it as members, so it is itself a diagnostic, and can be
 * another one's `related()` or `diagnostic_source()`.
 *
 * A moved-from report can only be destroyed or assigned to.
 */
class [[nodiscard]] MIETTE_EXPORT Report {
public:
    // --- construction ---------------------------------------------------------------------------

    /**
     * @brief Owns a diagnostic.
     *
     * @param diagnostic the diagnostic, copied or moved.
     * @param location where the report is made. It isn't recorded by default: most reports are made by
     * a conversion, inside some library.
     */
    template <class D>
        requires detail::reportable<std::remove_cvref_t<D>>
    Report(D&& diagnostic, // NOLINT(google-explicit-constructor)
           std::source_location location = std::source_location())
        : node_(std::make_unique<detail::DiagnosticNode<std::remove_cvref_t<D>>>(std::forward<D>(diagnostic), location)) {
        capture_handler();
    }

    /**
     * @brief Owns an error of the `result` package: its messages become causes of each other, and its notes
     * related diagnostics. `downcast_ref<result::BasicError<Kind>>()` finds it.
     *
     * @param error the error.
     */
    template <class Kind>
    Report(result::BasicError<Kind> error) // NOLINT(google-explicit-constructor)
        : node_(std::make_unique<detail::ErrorNode<Kind>>(std::move(error))) {
        capture_handler();
    }

    Report(const Report&) = delete;
    Report(Report&&) noexcept = default;
    Report& operator=(const Report&) = delete;
    Report& operator=(Report&&) noexcept = default;
    ~Report() = default;

    /**
     * @brief A report with only a message.
     *
     * @param message what went wrong.
     * @param location where; the caller's location by default.
     * @return the report of a `MietteDiagnostic`.
     */
    static Report msg(std::string message, std::source_location location = std::source_location::current());

    // --- context --------------------------------------------------------------------------------

    /**
     * @brief Puts a message on top, which says what was being done.
     *
     * The old message becomes the cause. The code, the help, the labels and the other parts are still
     * those of the old diagnostic, so the source is shown however often a report is wrapped.
     *
     * @param message for example "failed to load `cx.toml`".
     * @return the wrapped report.
     */
    Report wrap_err(std::string message) &&;
    /**
     * @brief Puts a message on top.
     *
     * @param message a function that returns the message.
     * @return the wrapped report.
     */
    template <std::invocable F>
    Report wrap_err_with(F&& message) && {
        return std::move(*this).wrap_err(std::string(std::invoke(std::forward<F>(message))));
    }
    /** @brief The same as `wrap_err`, by the name it has in `result::Error` and Rust's anyhow. */
    Report context(std::string message) &&;
    /** @brief The same as `wrap_err_with`. */
    template <std::invocable F>
    Report with_context(F&& message) && {
        return std::move(*this).wrap_err_with(std::forward<F>(message));
    }

    /**
     * @brief Sets the source code the labels are in, for a diagnostic that was made where only the text
     * was known, and not its name.
     *
     * A diagnostic that has source code of its own keeps it, as in Rust.
     *
     * @param source any `SourceCode`, or text (see `TextSource` for who owns it).
     * @return the changed report.
     */
    template <::miette::source_code S>
    Report with_source_code(S&& source) && {
        return std::move(*this).with_shared_source(detail::share_source(std::forward<S>(source)));
    }

    // --- the diagnostic -------------------------------------------------------------------------

    /** @brief The outermost diagnostic. */
    [[nodiscard]] DiagnosticRef diagnostic() const noexcept MIETTE_LIFETIMEBOUND;

    /** @brief What went wrong: the outermost message. */
    [[nodiscard]] std::string message() const;
    /** @brief The unique code, if there is one. */
    [[nodiscard]] std::optional<std::string> code() const;
    /** @brief The severity. */
    [[nodiscard]] Severity severity() const;
    /** @brief The advice, if there is any. */
    [[nodiscard]] std::optional<std::string> help() const;
    /** @brief Where to read more, if there is such a place. */
    [[nodiscard]] std::optional<std::string> url() const;
    /** @brief The source the labels are in, or null. */
    [[nodiscard]] const SourceCode* source_code() const MIETTE_LIFETIMEBOUND;
    /** @brief The labels. */
    [[nodiscard]] std::vector<LabeledSpan> labels() const;
    /** @brief The changes to the source code that solve the problem. */
    [[nodiscard]] std::vector<Fix> fixes() const;
    /** @brief Calls `f` with each related diagnostic: see `DiagnosticRef::for_each_related`. */
    template <std::invocable<DiagnosticRef> F>
    void for_each_related(F&& f) const {
        diagnostic().for_each_related(std::forward<F>(f));
    }
    /** @brief The cause to show in full, if there is one. */
    [[nodiscard]] std::optional<DiagnosticRef> diagnostic_source() const MIETTE_LIFETIMEBOUND;
    /** @brief The cause, if there is one. */
    [[nodiscard]] std::optional<DiagnosticRef> source() const MIETTE_LIFETIMEBOUND;
    /** @brief The status a program that ends with this error exits with, if the diagnostic says. */
    [[nodiscard]] std::optional<int> exit_code() const;

    /** @brief The diagnostic and its causes, outermost first. */
    [[nodiscard]] Chain chain() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief The innermost cause: what went wrong first. */
    [[nodiscard]] DiagnosticRef root_cause() const MIETTE_LIFETIMEBOUND;

    /** @brief What prints the report: what the hook made for it (see `set_hook`). */
    [[nodiscard]] const ReportHandler& handler() const noexcept MIETTE_LIFETIMEBOUND;
    /** @brief What prints the report, to change it. */
    [[nodiscard]] ReportHandler& handler_mut() noexcept MIETTE_LIFETIMEBOUND;

    /** @brief Where the report was made; `line() == 0` when that isn't known (a converted error). */
    [[nodiscard]] std::source_location location() const noexcept;

    // --- the original type ----------------------------------------------------------------------

    /** @brief Whether the report was made from an `E`, however often it was wrapped since. */
    template <class E>
    [[nodiscard]] bool is() const noexcept {
        return downcast_ref<E>() != nullptr;
    }
    /** @brief The `E` the report was made from, or null. */
    template <class E>
    [[nodiscard]] const E* downcast_ref() const noexcept MIETTE_LIFETIMEBOUND {
        return static_cast<const E*>(find(detail::TypeTag<E>::get()));
    }
    /** @brief The `E` the report was made from, to change it, or null. */
    template <class E>
    [[nodiscard]] E* downcast_mut() noexcept MIETTE_LIFETIMEBOUND {
        return static_cast<E*>(find(detail::TypeTag<E>::get()));
    }
    /**
     * @brief Takes the `E` the report was made from out of it.
     *
     * @return the `E`, without what it was wrapped in; or this report, unchanged, when it was made from
     * something else.
     */
    template <class E>
    [[nodiscard]] result::Result<E, Report> downcast() && {
        if (E* original = downcast_mut<E>()) {
            return result::Result<E, Report>(result::in_place_ok, std::move(*original));
        }
        return result::Result<E, Report>(result::in_place_err, std::move(*this));
    }

    // --- to other errors ------------------------------------------------------------------------

    /**
     * @brief A `result::Error` with the messages of the chain, for code that doesn't use this library.
     *
     * The other parts are lost, so there is no implicit conversion.
     */
    [[nodiscard]] result::Error into_result_error() const;

#if defined(__cpp_exceptions)
    /** @brief Throws the report in a `ReportException`, for code that needs exceptions. */
    [[noreturn]] void throw_() &&;
#endif

    /** @cond MIETTE_INTERNAL */
    explicit Report(std::unique_ptr<detail::ReportNode> node) : node_(std::move(node)) { capture_handler(); }
    /** @brief `ReportNode::find`. */
    [[nodiscard]] void* find(const void* tag) const noexcept {
        assert(node_ != nullptr && "a moved-from Report was used");
        return node_->find(tag);
    }
    /** @brief `ReportNode::handler`. */
    [[nodiscard]] const std::shared_ptr<ReportHandler>& node_handler() const noexcept { return node_->handler(); }
    /** @brief `ReportNode::backtrace`. */
    [[nodiscard]] const std::shared_ptr<const Backtrace>& node_backtrace() const noexcept { return node_->backtrace(); }
    /** @endcond */

private:
    /** @brief `with_source_code`, when it is known how to keep the source. */
    Report with_shared_source(std::shared_ptr<const SourceCode> source) &&;
    /** @brief Asks the hook for a handler, unless the node has one already. */
    void capture_handler();

    std::unique_ptr<detail::ReportNode> node_; ///< Null only when moved from.
};

/** @cond MIETTE_INTERNAL */
/**
 * @brief How `result` describes a report in the message of `unwrap()` and the like, which it finds by the name of this
 * function: in full, as Rust's `{:?}` does.
 */
MIETTE_EXPORT void debug_write(std::string& out, const Report& report);
/** @endcond */

/** @brief Another name for `Report`, as in Rust. */
using Error = Report;

/** @brief `result::Result` with a `Report` as its error. */
template <class T = void, class E = Report>
using Result = result::Result<T, E>;

// --- making reports -----------------------------------------------------------------------------

/**
 * @brief A report with a formatted message: Rust's `miette!`.
 *
 * @code
 * return miette::Err(miette::report("port {} is out of range", port));
 * @endcode
 *
 * @param format a `std::format` string, checked at compile time. For a message that isn't a format
 * string, use `Report::msg`.
 * @param args the values to format.
 * @return the report, which knows the caller's location.
 */
template <class... Args>
Report report(detail::LocatedFormat<std::type_identity_t<Args>...> format, Args&&... args) {
    return {MietteDiagnostic(std::format(format.format, std::forward<Args>(args)...)), format.location};
}

/**
 * @brief The parts besides the message that `report` can set. Name those you need, in this order:
 * `{.code = "net::timeout", .help = "try again"}`.
 */
struct ReportOptions {
    /** @brief A unique code, such as `parse::eof`. */
    std::optional<std::string> code = std::nullopt;
    /** @brief The severity; reports are errors without one. */
    std::optional<Severity> severity = std::nullopt;
    /** @brief Advice. */
    std::optional<std::string> help = std::nullopt;
    /** @brief Where to read more. */
    std::optional<std::string> url = std::nullopt;
    /** @brief The labels, in the source code given to `with_source_code`. */
    std::vector<LabeledSpan> labels = {};
};

namespace detail {

/** @brief The report with these parts. */
MIETTE_EXPORT Report make_report(std::string message, ReportOptions options, std::source_location location);

} // namespace detail

/**
 * @brief A report with a formatted message and other parts: Rust's `miette!` with options.
 *
 * @code
 * return miette::Err(miette::report({.code = "net::timeout", .help = "try again"}, "no answer from {}", host));
 * @endcode
 *
 * @param options the other parts.
 * @param format a `std::format` string, checked at compile time.
 * @param args the values to format.
 * @return the report, which knows the caller's location.
 */
template <class... Args>
Report report(ReportOptions options, detail::LocatedFormat<std::type_identity_t<Args>...> format, Args&&... args) {
    return detail::make_report(std::format(format.format, std::forward<Args>(args)...), std::move(options), format.location);
}

/**
 * @brief A report of a diagnostic, like the conversion, that also knows where it was made.
 *
 * @param diagnostic the diagnostic, copied or moved.
 * @param location where the report is made.
 * @return the report.
 */
template <class D>
    requires detail::reportable<std::remove_cvref_t<D>>
Report report(D&& diagnostic, std::source_location location = std::source_location::current()) {
    return {std::forward<D>(diagnostic), location};
}

/** @brief What `MIETTE_BAIL` and `MIETTE_ENSURE` call: `build_diagnostic`, which also takes a diagnostic as it is. */
namespace detail::report_arguments {

using detail::build_diagnostic;

template <class D>
    requires reportable<std::remove_cvref_t<D>>
[[nodiscard]] D&& build_diagnostic(D&& diagnostic) noexcept {
    return std::forward<D>(diagnostic);
}

} // namespace detail::report_arguments
} // namespace miette

#if RESULT_HAS_EXCEPTIONS

/**
 * @brief What `unwrap_or_throw()` on a `miette::Result` throws. Copies of the exception share the report.
 *
 * An exception must be copyable, and a report isn't: `std::current_exception()` of MSVC copies the exception, and one that
 * can't be copied byte by byte, so that the report would be destroyed twice.
 */
template <>
class result::ErrorException<miette::Report> : public std::runtime_error {
public:
    /** @param error the report, moved in. Exactly that: this exception converts to a report, so its copies would fit too. */
    template <std::same_as<miette::Report> R>
    explicit ErrorException(R error)
        : std::runtime_error(result::detail::debug_string(error)),
          error_(std::make_shared<miette::Report>(std::move(error))) {}

    /** @brief The report. */
    [[nodiscard]] const miette::Report& error() const& noexcept { return *error_; }
    /** @brief The report, moved out, also of the copies of this exception. */
    [[nodiscard]] miette::Report error() && noexcept { return std::move(*error_); }

private:
    std::shared_ptr<miette::Report> error_;
};

#endif
