/**
 * @file emitter.hpp
 * @brief `Emitter`, which prints the many diagnostics of a compiler or linter, and counts them.
 *
 * Rust's miette has nothing like it, so `<miette/miette.hpp>` doesn't include it.
 *
 * @code
 * miette::Emitter emitter(miette::EmitterOpts().max_errors(20));
 * for (const auto& file : files) {
 *     if (auto checked = check(file); checked.is_err()) {
 *         emitter.emit(std::move(checked).unwrap_err());
 *     }
 * }
 * return emitter.finish(); // prints "error: aborting due to 2 previous errors"
 * @endcode
 */
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <miette/export.hpp>

#include "detail/config.hpp"
#include "report.hpp"

namespace miette {

/** @brief What an `Emitter` writes. */
enum class Format {
    Human, ///< Each report as its handler writes it, with an empty line after it.
    Json,  ///< One JSON object per line, for programs: that of `JsonReportHandler`.
    Short, ///< `file:line:column: error[code]: message`, for editors. An advice is a `note`, as other tools call it.
};

/** @brief The options of an `Emitter`. */
class MIETTE_EXPORT EmitterOpts {
public:
    /** @brief The defaults. */
    EmitterOpts() = default;

    /** @brief After how many errors to stop; 0, the default, is never. Warnings don't count. */
    [[nodiscard]] EmitterOpts max_errors(std::size_t count) &&;
    /** @brief What to write; `Format::Human` by default. */
    [[nodiscard]] EmitterOpts format(Format format) &&;
    /** @brief Whether to leave out diagnostics that say the same about the same place as an earlier one. The default. */
    [[nodiscard]] EmitterOpts deduplicate(bool deduplicate) &&;
    /** @brief Whether `finish` writes everything, by source name and offset, instead of `emit` right away. Off by default. */
    [[nodiscard]] EmitterOpts sorted(bool sorted) &&;
    /** @brief Whether `finish` fails when there were only warnings: `-Werror`. They still look like warnings. */
    [[nodiscard]] EmitterOpts deny_warnings(bool deny) &&;
    /**
     * @brief Where to write; to standard error by default.
     *
     * @param output is given one or more whole diagnostics at a time, and is never called by two threads at once. It must
     * not use the emitter.
     * @return the changed options.
     */
    [[nodiscard]] EmitterOpts output(std::function<void(std::string_view)> output) &&;

private:
    friend class Emitter;

    std::size_t max_errors_ = 0;
    Format format_ = Format::Human;
    bool deduplicate_ = true;
    bool sorted_ = false;
    bool deny_warnings_ = false;
    std::function<void(std::string_view)> output_;
};

/**
 * @brief What `Emitter::finish` fails with. It is a diagnostic, whose message is the summary.
 *
 * The summary was printed already, so `RESULT_MAIN` only exits with 1.
 */
class MIETTE_EXPORT EmittedErrors {
public:
    /**
     * @param errors the errors that were emitted.
     * @param warnings the warnings that were emitted.
     */
    EmittedErrors(std::size_t errors, std::size_t warnings) noexcept : errors_(errors), warnings_(warnings) {}

    /** @brief For example `aborting due to 1 previous error; 2 warnings emitted`. */
    [[nodiscard]] std::string message() const;
    /** @brief The errors that were emitted. It is 0 when warnings were denied. */
    [[nodiscard]] std::size_t errors() const noexcept { return errors_; }
    /** @brief The warnings that were emitted. */
    [[nodiscard]] std::size_t warnings() const noexcept { return warnings_; }

private:
    std::size_t errors_;
    std::size_t warnings_;
};

/**
 * @brief Prints diagnostics one after the other, and at the end how many there were.
 *
 * `emit` can be called by several threads at once; each diagnostic is written whole. Everything else is for one thread.
 */
class MIETTE_EXPORT Emitter {
public:
    /** @param options the options. */
    explicit Emitter(EmitterOpts options = EmitterOpts());
    Emitter(const Emitter&) = delete;
    Emitter& operator=(const Emitter&) = delete;
    ~Emitter();

    /**
     * @brief Prints a diagnostic, unless it is a duplicate or there were too many errors already.
     *
     * @param report the diagnostic; one of any type converts to a report.
     * @return whether to go on: false once there are `max_errors` errors.
     */
    bool emit(Report report);

    /** @brief The errors so far, without duplicates. */
    [[nodiscard]] std::size_t errors() const;
    /** @brief The warnings so far, without duplicates. */
    [[nodiscard]] std::size_t warnings() const;

    /**
     * @brief Prints what `sorted` held back, and how many errors and warnings there were, if there were any. The
     * emitter then starts anew.
     *
     * @return an `EmittedErrors` when there was an error, or a warning with `deny_warnings`.
     */
    Result<> finish();

private:
    struct State;

    std::unique_ptr<State> state_;
};

} // namespace miette
