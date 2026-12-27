/**
 * @file emitter.cpp
 * @brief `Emitter`. The wording of the summary is rustc's.
 */
#include <miette/emitter.hpp>

#include <algorithm>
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

/** @brief The diagnostic in the format `Short`; what is related to it follows when `depth` is more than 0. */
void append_short(std::string& out, DiagnosticRef d, const SourceCode* parent_source, int depth) {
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
    if (depth > 0) {
        d.for_each_related([&](DiagnosticRef related) { append_short(out, related, source, depth - 1); });
    }
}

/** @brief A text that is the same for diagnostics that say the same about the same place. */
std::string identity(DiagnosticRef d) {
    std::string key = std::to_string(static_cast<int>(d.severity()));
    const auto add = [&key](std::string_view part) {
        key += '|' + std::to_string(part.size()) + ':';
        key += part;
    };
    add(d.code().value_or(""));
    std::size_t causes = 0;
    for (const DiagnosticRef cause : Chain(d)) {
        add(cause.message());
        if (++causes == 16) {
            break;
        }
    }
    add(place_of(d, d.source_code()).source);
    for (const LabeledSpan& label : d.labels()) {
        add(std::to_string(label.offset()) + '+' + std::to_string(label.len()));
        add(label.label().value_or(""));
        if (const SourceCode* other = rendering::other_source(label, d.source_code())) {
            add(rendering::name_of(*other, label.inner()).value_or(""));
        }
    }
    return key;
}

/** @brief Adds the fixes of a diagnostic to those of its source; and, while `depth` is more than 0, those related to it. */
void collect_fixes(std::vector<SourceFixes>& all, DiagnosticRef d, const SourceCode* parent_source, int depth) {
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
    if (depth > 0) {
        d.for_each_related([&](DiagnosticRef related) { collect_fixes(all, related, source, depth - 1); });
    }
}

} // namespace

// --- the summary --------------------------------------------------------------------------------

std::string EmittedErrors::message() const {
    if (errors_ == 0) {
        return "aborting due to " + counted(warnings_, "warning") + ", because warnings are denied";
    }
    std::string text = "aborting due to " + counted(errors_, "previous error");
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
            append_short(text, report, nullptr, 1);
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
    std::string key = state_->options.deduplicate_ ? identity(report) : std::string();
    std::vector<SourceFixes> fixes;
    collect_fixes(fixes, report, nullptr, 1);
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
    {
        const std::lock_guard lock(state_->counting);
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
        const EmittedErrors failure(errors, warnings);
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
