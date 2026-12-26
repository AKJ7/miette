/**
 * @file interop.cpp
 * @brief Reports as exceptions, and exceptions as reports.
 */
#include <miette/interop.hpp>

#if defined(__cpp_exceptions)

namespace miette {
namespace {

/** @brief The report of a `ReportException` that was caught, which other copies of it may still have. */
class SharedNode final : public detail::ReportNode {
public:
    /** @param report the report, with its owner. */
    explicit SharedNode(std::shared_ptr<Report> report) noexcept
        : ReportNode(report->location()), report_(std::move(report)) {
        set_handler(report_->node_handler());
    }

    [[nodiscard]] DiagnosticRef diagnostic() const noexcept override { return report_->diagnostic(); }
    [[nodiscard]] void* find(const void* tag) noexcept override { return report_->find(tag); }

private:
    std::shared_ptr<Report> report_;
};

/** @brief The report of the exception being handled. */
Report describe_exception(std::string message, std::optional<std::string> code = std::nullopt) {
    return Report(std::make_unique<detail::DescribedNode<std::exception_ptr>>(std::current_exception(),
                                                                              std::move(message), std::move(code)));
}

} // namespace

ReportException::ReportException(Report report)
    : state_(std::make_shared<State>(State{std::move(report), std::string()})) {
    state_->what = state_->report.into_result_error().to_string();
}

ReportException::~ReportException() = default;

const char* ReportException::what() const noexcept { return state_->what.c_str(); }
const Report& ReportException::report() const noexcept { return state_->report; }

void Report::throw_() && { throw ReportException(std::move(*this)); }

Report current_exception_report() {
    try {
        throw;
    } catch (const ReportException& e) {
        return Report(std::make_unique<SharedNode>(std::shared_ptr<Report>(e.state_, &e.state_->report)));
    } catch (const std::system_error& e) {
        return describe_exception(e.what(), detail::to_text(e.code()));
    } catch (const std::exception& e) {
        return describe_exception(e.what());
    } catch (...) {
        return describe_exception("unknown exception");
    }
}

} // namespace miette

#endif
