/**
 * @file emitter.cpp
 * @brief `Emitter`. The wording of the summary is rustc's.
 */
#include <miette/emitter.hpp>

#include <algorithm>
#include <functional>
#include <iterator>
#include <mutex>
#include <optional>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include <miette/format.hpp>
#include <miette/json.hpp>

#include "render/common.hpp"
#include "render/sarif.hpp"
#include "unicode/text.hpp"

namespace miette {

// --- options ------------------------------------------------------------------------------------

EmitterOpts EmitterOpts::max_errors(std::size_t count) && {
    max_errors_ = count;
    return std::move(*this);
}

EmitterOpts EmitterOpts::format(Format format) && {
    format_ = format;
    return std::move(*this);
}

EmitterOpts EmitterOpts::deduplicate(bool deduplicate) && {
    deduplicate_ = deduplicate;
    return std::move(*this);
}

EmitterOpts EmitterOpts::sorted(bool sorted) && {
    sorted_ = sorted;
    return std::move(*this);
}

EmitterOpts EmitterOpts::deny_warnings(bool deny) && {
    deny_warnings_ = deny;
    return std::move(*this);
}

EmitterOpts EmitterOpts::tool(std::string name, std::string version) && {
    tool_ = std::move(name);
    tool_version_ = std::move(version);
    return std::move(*this);
}

EmitterOpts EmitterOpts::output(std::function<void(std::string_view)> output) && {
    output_ = std::move(output);
    return std::move(*this);
}

// --- one diagnostic -----------------------------------------------------------------------------

namespace {

/** @brief `1 error`, `2 errors`. */
std::string counted(std::size_t count, std::string_view noun) {
    std::string text = std::to_string(count) + ' ';
    text += noun;
    return count == 1 ? text : text + 's';
}

/** @brief Where a diagnostic is. */
struct Place {
    std::string source; ///< The name of the source, or empty.
    std::size_t offset = 0;
    std::string line_and_column{}; ///< `line:column`, or empty when there is no label in a source.
};

/** @brief The place of the primary label, or else of the first one. */
Place place_of(DiagnosticRef d, const SourceCode* source) {
    const std::vector<rendering::SourceLabels> sources = rendering::labels_by_source(d, source);
    if (sources.empty()) {
        return {};
    }
    const std::vector<LabeledSpan>& labels = sources.front().labels; // by offset, and never empty
    const auto primary = std::ranges::find_if(labels, &LabeledSpan::primary);
    const LabeledSpan& label = primary != labels.end() ? *primary : labels.front();
    const auto read = sources.front().source->read_span(label.inner(), 0, 0);
    if (read.is_err()) {
        return {};
    }
    const SpanContents& contents = **read;
    return {std::string(contents.name().value_or("")), label.offset(),
            std::to_string(contents.line() + 1) + ':' + std::to_string(contents.column() + 1)};
}

/** @brief Appends a text on one line. */
void append_line(std::string& out, std::string_view text) {
    for (const char c : text) {
        out += c == '\n' || c == '\r' ? ' ' : c;
    }
}

/** @brief The diagnostic in the format `Short`; what is related to it follows. */
void append_short(std::string& out, const rendering::Level& level, DiagnosticRef d, const SourceCode* parent_source) {
    const SourceCode* source = d.source_code() != nullptr ? d.source_code() : parent_source;
    if (const Place place = place_of(d, source); !place.line_and_column.empty()) {
        append_line(out, place.source.empty() ? "<source>" : std::string_view(place.source));
        out += ':' + place.line_and_column + ": ";
    }
    const Severity severity = d.severity();
    out += severity == Severity::Advice ? "note" : severity == Severity::Warning ? "warning" : "error";
    if (const std::optional<std::string> code = d.code()) {
        out += '[';
        append_line(out, *code);
        out += ']';
    }
    std::size_t causes = 0;
    for (const DiagnosticRef cause : Chain(d)) {
        out += ": ";
        append_line(out, cause.message());
        if (++causes == 16) { // they could go in a circle
            break;
        }
    }
    out += '\n';
    d.for_each_related([&](DiagnosticRef related) {
        if (level.admits(related)) {
            append_short(out, rendering::Level(related, level), related, source);
        }
    });
}

/** @brief Appends a part of an `identity`, with its size, so that no two lists of parts make the same text. */
void append_part(std::string& key, std::string_view part) {
    key += std::to_string(part.size()) + ':';
    key += part;
}

/** @brief Appends what a diagnostic itself says, and where: all but its causes and what is related to it. */
void append_own_parts(std::string& key, DiagnosticRef d, const SourceCode* source) {
    const auto add = [&key](std::string_view part) { append_part(key, part); };
    const auto add_span = [&add](const SourceSpan& span) {
        add(std::to_string(span.offset()) + '+' + std::to_string(span.len()));
    };
    add(std::to_string(static_cast<int>(d.severity())));
    add(d.code().value_or(""));
    add(d.message());
    add(d.help().value_or(""));
    add(d.url().value_or(""));
    const std::vector<LabeledSpan> labels = d.labels();
    add(std::to_string(labels.size()));
    for (const LabeledSpan& label : labels) {
        add_span(label.inner());
        add(label.primary() ? "primary" : "");
        add(label.label().value_or(""));
        const SourceCode* other = rendering::other_source(label, source);
        const SourceCode* in = other != nullptr ? other : source;
        if (in == nullptr) {
            continue;
        }
        add(rendering::name_of(*in, label.inner()).value_or(""));
        // A source may have no name, or share it with another. So the lines where the label begins count too; not where
        // the text is in memory, which can be used again for another.
        const auto lines = in->read_span(SourceSpan(label.offset(), 0), 1, 1);
        add(lines.is_ok() ? std::to_string(std::hash<std::string_view>{}((*lines)->data())) : "");
    }
    const std::vector<Fix> fixes = d.fixes();
    add(std::to_string(fixes.size()));
    for (const Fix& fix : fixes) {
        add(fix.message());
        add(fix.is_certain() ? "" : "guess");
        add(std::to_string(fix.edits().size()));
        for (const FixEdit& edit : fix.edits()) {
            add_span(edit.span());
            add(edit.replacement());
        }
    }
}

/** @brief A text that is the same for diagnostics that say the same about the same place. */
std::string identity(const rendering::Level& level, DiagnosticRef d, const SourceCode* parent_source) {
    const SourceCode* source = d.source_code() != nullptr ? d.source_code() : parent_source;
    std::string key;
    append_own_parts(key, d, source);
    const auto add_related = [&](DiagnosticRef of, const SourceCode* of_source) {
        of.for_each_related([&](DiagnosticRef related) {
            if (level.admits(related)) {
                append_part(key, identity(rendering::Level(related, level), related, of_source));
            }
        });
    };
    add_related(d, source);
    for (const rendering::Cause& cause : rendering::causes_of(d)) {
        key += '|';
        if (!cause.in_full) {
            append_part(key, cause.diagnostic.message());
            continue;
        }
        const SourceCode* own = cause.diagnostic.source_code();
        append_own_parts(key, cause.diagnostic, own != nullptr ? own : source);
        add_related(cause.diagnostic, own != nullptr ? own : source);
    }
    return key;
}

/** @brief Adds the fixes of a diagnostic, and of those related to it, to those of its source. */
void collect_fixes(std::vector<SourceFixes>& all, const rendering::Level& level, DiagnosticRef d,
                   const SourceCode* parent_source) {
    const SourceCode* source = d.source_code() != nullptr ? d.source_code() : parent_source;
    if (std::vector<Fix> fixes = d.fixes(); !fixes.empty() && source != nullptr) {
        const std::string name = rendering::name_of(*source, SourceSpan(0, 0)).value_or("");
        if (!name.empty()) {
            auto found = std::ranges::find(all, name, &SourceFixes::source);
            if (found == all.end()) {
                found = all.insert(found, {name, {}});
            }
            found->fixes.insert(found->fixes.end(), std::make_move_iterator(fixes.begin()),
                                std::make_move_iterator(fixes.end()));
        }
    }
    d.for_each_related([&](DiagnosticRef related) {
        if (level.admits(related)) {
            collect_fixes(all, rendering::Level(related, level), related, source);
        }
    });
}

} // namespace

// --- the summary --------------------------------------------------------------------------------

std::string EmittedErrors::message() const {
    if (errors_ == 0) {
        return "aborting due to " + counted(warnings_, "warning") + ", because warnings are denied";
    }
    std::string text = reached_limit_ ? "stopped after " + counted(errors_, "error") + ", the limit"
                                      : "aborting due to " + counted(errors_, "previous error");
    return warnings_ == 0 ? text : text + "; " + counted(warnings_, "warning") + " emitted";
}

// --- Emitter ------------------------------------------------------------------------------------

struct Emitter::State {
    EmitterOpts options;

    std::mutex counting; ///< For what is below, up to `writing`.
    std::size_t errors = 0;
    std::size_t warnings = 0;
    std::unordered_set<std::string> seen{};
    std::vector<Report> held{}; ///< For `finish`, with the option `sorted` or `Format::Sarif`.
    std::vector<SourceFixes> fixes{};

    std::mutex writing; ///< For the output. Never locked together with the other one.

    explicit State(EmitterOpts opts) : options(std::move(opts)) {}

    [[nodiscard]] bool holds_back() const noexcept { return options.sorted_ || options.format_ == Format::Sarif; }
    [[nodiscard]] bool is_full() const noexcept { return options.max_errors_ != 0 && errors >= options.max_errors_; }

    void write(const std::string& text) {
        const std::lock_guard lock(writing);
        if (options.output_) {
            options.output_(text);
        } else {
            detail::write_to_stderr(text);
        }
    }

    [[nodiscard]] std::string rendered(const Report& report) const {
        std::string text;
        switch (options.format_) {
        case Format::Human:
            text = render(report);
            text += text.ends_with('\n') ? "\n" : "\n\n";
            break;
        case Format::Json:
            JsonReportHandler().render_report(text, report);
            text += '\n';
            break;
        case Format::Short:
            append_short(text, rendering::Level(report), report, nullptr);
            break;
        case Format::Sarif: // one document, which `finish` writes
            break;
        }
        return unicode::to_valid(text);
    }

    /** @brief The summary, which is a diagnostic too for a program that reads JSON. */
    void summarize(const std::string& message, Severity severity) {
        if (options.format_ == Format::Sarif) {
            return;
        }
        std::string text;
        if (options.format_ == Format::Json) {
            JsonReportHandler().render_report(text, MietteDiagnostic(message).with_severity(severity));
        } else {
            text = (severity == Severity::Error ? "error: " : "warning: ") + message;
        }
        write(text + '\n');
    }
};

Emitter::Emitter(EmitterOpts options) : state_(std::make_unique<State>(std::move(options))) {}
Emitter::~Emitter() = default;

bool Emitter::emit(Report report) {
    // The diagnostic's own code runs without a lock.
    const Severity severity = report.severity();
    std::string key = state_->options.deduplicate_ ? identity(rendering::Level(report), report, nullptr) : std::string();
    std::vector<SourceFixes> fixes;
    collect_fixes(fixes, rendering::Level(report), report, nullptr);
    bool go_on = true;
    {
        const std::lock_guard lock(state_->counting);
        if (state_->is_full()) {
            return false;
        }
        if (state_->options.deduplicate_ && !state_->seen.insert(std::move(key)).second) {
            return true;
        }
        state_->errors += severity == Severity::Error ? 1 : 0;
        state_->warnings += severity == Severity::Warning ? 1 : 0;
        go_on = !state_->is_full();
        for (SourceFixes& of_source : fixes) {
            const auto found = std::ranges::find(state_->fixes, of_source.source, &SourceFixes::source);
            if (found == state_->fixes.end()) {
                state_->fixes.push_back(std::move(of_source));
            } else {
                found->fixes.insert(found->fixes.end(), std::make_move_iterator(of_source.fixes.begin()),
                                    std::make_move_iterator(of_source.fixes.end()));
            }
        }
        if (state_->holds_back()) {
            state_->held.push_back(std::move(report));
            return go_on;
        }
    }
    state_->write(state_->rendered(report));
    return go_on;
}

std::size_t Emitter::errors() const {
    const std::lock_guard lock(state_->counting);
    return state_->errors;
}

std::size_t Emitter::warnings() const {
    const std::lock_guard lock(state_->counting);
    return state_->warnings;
}

Result<> Emitter::finish() {
    std::vector<Report> held;
    std::size_t errors = 0;
    std::size_t warnings = 0;
    bool reached_limit = false;
    {
        const std::lock_guard lock(state_->counting);
        reached_limit = state_->is_full();
        held = std::exchange(state_->held, {});
        errors = std::exchange(state_->errors, std::size_t{0});
        warnings = std::exchange(state_->warnings, std::size_t{0});
        state_->seen.clear();
    }

    struct Entry {
        Place place;
        const Report* report;
    };
    std::vector<Entry> entries;
    entries.reserve(held.size());
    for (const Report& report : held) {
        entries.push_back({place_of(report, report.source_code()), &report});
    }
    if (state_->options.sorted_) {
        std::ranges::stable_sort(entries, {}, [](const Entry& e) { return std::tie(e.place.source, e.place.offset); });
    }
    if (state_->options.format_ == Format::Sarif) {
        std::vector<const Report*> reports;
        std::ranges::transform(entries, std::back_inserter(reports), &Entry::report);
        state_->write(rendering::sarif_document(state_->options.tool_, state_->options.tool_version_, reports) + '\n');
    } else {
        for (const Entry& entry : entries) {
            state_->write(state_->rendered(*entry.report));
        }
    }

    if (errors > 0 || (warnings > 0 && state_->options.deny_warnings_)) {
        const EmittedErrors failure(errors, warnings, reached_limit);
        state_->summarize(failure.message(), Severity::Error);
        return Err(Report(failure));
    }
    if (warnings > 0) {
        state_->summarize(counted(warnings, "warning") + " emitted", Severity::Warning);
    }
    return Ok();
}

std::vector<SourceFixes> Emitter::take_fixes() {
    const std::lock_guard lock(state_->counting);
    return std::exchange(state_->fixes, {});
}

} // namespace miette
