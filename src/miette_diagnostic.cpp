/**
 * @file miette_diagnostic.cpp
 * @brief `MietteDiagnostic`, and the options of `MIETTE_BAIL` and `MIETTE_ENSURE`.
 */
#include <miette/miette_diagnostic.hpp>

namespace miette {

// --- construction -------------------------------------------------------------------------------

MietteDiagnostic::MietteDiagnostic(std::string message) noexcept : message_(std::move(message)) {}

// --- setting the parts --------------------------------------------------------------------------

// Each one changes this diagnostic and moves it into the returned one, so a chain copies nothing.

MietteDiagnostic MietteDiagnostic::with_code(std::string code) && noexcept {
    code_ = std::move(code);
    return std::move(*this);
}

MietteDiagnostic MietteDiagnostic::with_severity(Severity severity) && noexcept {
    severity_ = severity;
    return std::move(*this);
}

MietteDiagnostic MietteDiagnostic::with_help(std::string help) && noexcept {
    help_ = std::move(help);
    return std::move(*this);
}

MietteDiagnostic MietteDiagnostic::with_url(std::string url) && noexcept {
    url_ = std::move(url);
    return std::move(*this);
}

// --- labels -------------------------------------------------------------------------------------

// `with_` replaces the labels, `and_` adds to them.

MietteDiagnostic MietteDiagnostic::with_label(LabeledSpan label) && {
    labels_.clear();
    return std::move(*this).and_label(std::move(label));
}

MietteDiagnostic MietteDiagnostic::with_labels(std::vector<LabeledSpan> labels) && noexcept {
    labels_ = std::move(labels);
    return std::move(*this);
}

MietteDiagnostic MietteDiagnostic::and_label(LabeledSpan label) && {
    labels_.push_back(std::move(label));
    return std::move(*this);
}

MietteDiagnostic MietteDiagnostic::and_labels(std::vector<LabeledSpan> labels) && {
    labels_.insert(labels_.end(), std::make_move_iterator(labels.begin()), std::make_move_iterator(labels.end()));
    return std::move(*this);
}

// --- fixes --------------------------------------------------------------------------------------

MietteDiagnostic MietteDiagnostic::with_fix(Fix fix) && {
    fixes_.clear();
    return std::move(*this).and_fix(std::move(fix));
}

MietteDiagnostic MietteDiagnostic::and_fix(Fix fix) && {
    fixes_.push_back(std::move(fix));
    return std::move(*this);
}

// --- reading the parts --------------------------------------------------------------------------

const std::string& MietteDiagnostic::message() const noexcept { return message_; }
const std::optional<std::string>& MietteDiagnostic::code() const noexcept { return code_; }
std::optional<Severity> MietteDiagnostic::severity() const noexcept { return severity_; }
const std::optional<std::string>& MietteDiagnostic::help() const noexcept { return help_; }
const std::optional<std::string>& MietteDiagnostic::url() const noexcept { return url_; }
const std::vector<LabeledSpan>& MietteDiagnostic::labels() const noexcept { return labels_; }
const std::vector<Fix>& MietteDiagnostic::fixes() const noexcept { return fixes_; }
const SourceCode* MietteDiagnostic::source_code() const noexcept { return source_.get(); }

namespace detail {

// --- the options of the macros ------------------------------------------------------------------

DiagnosticOption::DiagnosticOption(Setter setter, std::string text) noexcept : setter_(setter), text_(std::move(text)) {}
DiagnosticOption::DiagnosticOption(Severity severity) noexcept : severity_(severity) {}
DiagnosticOption::DiagnosticOption(std::vector<LabeledSpan> labels) noexcept : labels_(std::move(labels)) {}

MietteDiagnostic DiagnosticOption::apply(MietteDiagnostic diagnostic) && {
    // An option is one of three kinds: a text and where it goes, a severity, or else labels.
    if (setter_ != nullptr) {
        return (std::move(diagnostic).*setter_)(std::move(text_));
    }
    if (severity_) {
        return std::move(diagnostic).with_severity(*severity_);
    }
    return std::move(diagnostic).with_labels(std::move(labels_));
}

} // namespace detail
} // namespace miette
