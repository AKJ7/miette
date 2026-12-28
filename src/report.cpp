/**
 * @file report.cpp
 * @brief `Report`: the wrappers that add context and source code, and what doesn't depend on the type of
 * the diagnostic.
 */
#include <miette/report.hpp>

namespace miette {
namespace detail {

// Defined here and not in the class, so the vtable is in one object file.
ReportNode::~ReportNode() = default;

std::optional<DiagnosticRef> ErrorMessage::source() const noexcept {
    return next_ != nullptr ? std::optional<DiagnosticRef>(*next_) : std::nullopt;
}

std::vector<ErrorMessage> ErrorMessage::link(std::span<const std::string> chain, std::span<const std::string> notes) {
    std::vector<ErrorMessage> messages(chain.begin(), chain.end());
    if (messages.empty()) {
        messages.emplace_back(std::string()); // of a moved-from error
    }
    for (std::size_t i = 1; i < messages.size(); ++i) {
        messages[i - 1].next_ = &messages[i];
    }
    messages.front().notes_ = std::vector<ErrorMessage>(notes.begin(), notes.end());
    return messages;
}

namespace {

/**
 * @brief A node that wraps another, and is a diagnostic itself: with the parts of the inner one, except for
 * those a derived class replaces.
 */
class WrapperNode : public ReportNode {
public:
    explicit WrapperNode(std::unique_ptr<ReportNode> inner) noexcept
        : ReportNode(inner->location()), inner_(std::move(inner)) {
        set_handler(inner_->handler());
        set_backtrace(inner_->backtrace());
    }

    [[nodiscard]] void* find(const void* tag) noexcept override { return inner_->find(tag); }

    [[nodiscard]] DiagnosticRef inner() const noexcept { return inner_->diagnostic(); }
    [[nodiscard]] std::optional<std::string> code() const { return inner().code(); }
    [[nodiscard]] Severity severity() const { return inner().severity(); }
    [[nodiscard]] std::optional<std::string> help() const { return inner().help(); }
    [[nodiscard]] std::optional<std::string> url() const { return inner().url(); }
    [[nodiscard]] const SourceCode* source_code() const { return inner().source_code(); }
    [[nodiscard]] std::vector<LabeledSpan> labels() const { return inner().labels(); }
    [[nodiscard]] std::vector<Fix> fixes() const { return inner().fixes(); }
    [[nodiscard]] std::optional<int> exit_code() const { return inner().exit_code(); }
    template <class F>
    void for_each_related(F&& f) const {
        inner().for_each_related(f);
    }

private:
    std::unique_ptr<ReportNode> inner_;
};

/** @brief Adds a message: miette's `ContextError`. */
class ContextNode final : public WrapperNode {
public:
    ContextNode(std::unique_ptr<ReportNode> inner, std::string message) noexcept
        : WrapperNode(std::move(inner)), message_(std::move(message)) {}

    [[nodiscard]] DiagnosticRef diagnostic() const noexcept override { return *this; }

    [[nodiscard]] const std::string& message() const noexcept { return message_; }
    // The inner diagnostic is a cause, but not one to show in full: this one has its parts.
    [[nodiscard]] std::optional<DiagnosticRef> source() const { return inner(); }
    [[nodiscard]] std::optional<DiagnosticRef> diagnostic_source() const { return std::nullopt; }

private:
    std::string message_;
};

/** @brief Adds source code: miette's `WithSourceCode`. */
class SourceNode final : public WrapperNode {
public:
    SourceNode(std::unique_ptr<ReportNode> inner, std::shared_ptr<const SourceCode> source) noexcept
        : WrapperNode(std::move(inner)), source_(std::move(source)) {}

    [[nodiscard]] DiagnosticRef diagnostic() const noexcept override { return *this; }

    [[nodiscard]] std::string message() const { return inner().message(); }
    [[nodiscard]] const SourceCode* source_code() const {
        const SourceCode* own = inner().source_code();
        return own != nullptr ? own : source_.get();
    }
    [[nodiscard]] std::optional<DiagnosticRef> source() const { return inner().source(); }
    [[nodiscard]] std::optional<DiagnosticRef> diagnostic_source() const { return inner().diagnostic_source(); }

private:
    std::shared_ptr<const SourceCode> source_;
};

} // namespace

Report make_report(std::string message, ReportOptions options, std::source_location location) {
    MietteDiagnostic made(std::move(message));
    if (options.code) {
        made = std::move(made).with_code(*std::move(options.code));
    }
    if (options.severity) {
        made = std::move(made).with_severity(*options.severity);
    }
    if (options.help) {
        made = std::move(made).with_help(*std::move(options.help));
    }
    if (options.url) {
        made = std::move(made).with_url(*std::move(options.url));
    }
    return {std::move(made).with_labels(std::move(options.labels)), location};
}

} // namespace detail

// --- construction -------------------------------------------------------------------------------

Report Report::msg(std::string message, std::source_location location) {
    return {MietteDiagnostic(std::move(message)), location};
}

void Report::capture_handler() {
    if (!node_->handler()) {
        node_->set_handler(detail::make_handler(node_->diagnostic()));
        if (std::shared_ptr<const Backtrace> backtrace = detail::capture_backtrace()) {
            node_->set_backtrace(backtrace);
            node_->handler()->set_backtrace(std::move(backtrace));
        }
    }
}

// --- context ------------------------------------------------------------------------------------

Report Report::wrap_err(std::string message) && {
    assert(node_ != nullptr && "a moved-from Report was used");
    return Report(std::make_unique<detail::ContextNode>(std::move(node_), std::move(message)));
}

Report Report::context(std::string message) && { return std::move(*this).wrap_err(std::move(message)); }

Report Report::with_shared_source(std::shared_ptr<const SourceCode> source) && {
    assert(node_ != nullptr && "a moved-from Report was used");
    return Report(std::make_unique<detail::SourceNode>(std::move(node_), std::move(source)));
}

// --- the diagnostic -----------------------------------------------------------------------------

DiagnosticRef Report::diagnostic() const noexcept {
    assert(node_ != nullptr && "a moved-from Report was used");
    return node_->diagnostic();
}

std::string Report::message() const { return diagnostic().message(); }
std::optional<std::string> Report::code() const { return diagnostic().code(); }
Severity Report::severity() const { return diagnostic().severity(); }
std::optional<std::string> Report::help() const { return diagnostic().help(); }
std::optional<std::string> Report::url() const { return diagnostic().url(); }
const SourceCode* Report::source_code() const { return diagnostic().source_code(); }
std::vector<LabeledSpan> Report::labels() const { return diagnostic().labels(); }
std::vector<Fix> Report::fixes() const { return diagnostic().fixes(); }
std::optional<DiagnosticRef> Report::diagnostic_source() const { return diagnostic().diagnostic_source(); }
std::optional<DiagnosticRef> Report::source() const { return diagnostic().source(); }
std::optional<int> Report::exit_code() const { return diagnostic().exit_code(); }

Chain Report::chain() const noexcept { return Chain(diagnostic()); }

DiagnosticRef Report::root_cause() const {
    DiagnosticRef innermost = diagnostic();
    for (const DiagnosticRef cause : chain()) {
        innermost = cause;
    }
    return innermost;
}

const ReportHandler& Report::handler() const noexcept {
    assert(node_ != nullptr && "a moved-from Report was used");
    return *node_->handler();
}

ReportHandler& Report::handler_mut() noexcept {
    assert(node_ != nullptr && "a moved-from Report was used");
    return *node_->handler();
}

std::source_location Report::location() const noexcept {
    assert(node_ != nullptr && "a moved-from Report was used");
    return node_->location();
}

void debug_write(std::string& out, const Report& report) { report.handler().debug(report.diagnostic(), out); }

// --- to other errors ----------------------------------------------------------------------------

result::Error Report::into_result_error() const {
    std::vector<std::string> messages;
    for (const DiagnosticRef d : chain()) {
        messages.push_back(d.message());
    }
    result::Error error(std::move(messages.back()), location());
    messages.pop_back();
    for (; !messages.empty(); messages.pop_back()) {
        error = std::move(error).context(std::move(messages.back()));
    }
    return error;
}

} // namespace miette
