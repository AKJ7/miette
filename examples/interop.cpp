// Other errors as reports: error codes, exceptions, strings, result::Error, std::expected; and back.
//
//   cx run --example interop

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <version>
#if defined(__cpp_lib_expected)
#include <expected>
#endif

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

enum class Step { Connect, Login, Query, Decode };

result::Result<int, std::errc> connect(bool ok) {
    return ok ? result::Result<int, std::errc>(result::Ok(3)) : result::Err(std::errc::permission_denied);
}
result::Result<int, std::string> login(bool ok) {
    return ok ? result::Result<int, std::string>(result::Ok(7)) : result::Err(std::string("wrong password"));
}
result::Result<int, result::Error> query(bool ok) {
    if (!ok) {
        return result::fail("table `{}` doesn't exist", "users");
    }
    return result::Ok(1);
}
int decode(bool ok) { return ok ? 42 : throw std::runtime_error("bad row"); }

// `?` turns each of these errors into a Report.
miette::Result<int> run(std::optional<Step> failing) {
    RESULT_TRY_VOID(connect(failing != Step::Connect));
    RESULT_TRY_VOID(login(failing != Step::Login));
    RESULT_TRY_VOID(query(failing != Step::Query).context("the query failed"));
    return miette::try_call([&] { return decode(failing != Step::Decode); });
}

} // namespace

int main() {
    std::cout << "ok: " << *run(std::nullopt) << '\n';
    for (const Step step : {Step::Connect, Step::Login, Step::Query, Step::Decode}) {
        example::print(run(step).error());
    }

    // The original error is still there.
    const miette::Report denied = run(Step::Connect).unwrap_err();
    std::cout << "permission denied: " << (denied.is<std::errc>() ? "yes" : "no") << '\n';

    // One step at a time: into_diagnostic for map_err, and wrap_err for any result or optional.
    const miette::Result<int> mapped = connect(false).map_err(miette::into_diagnostic);
    example::print(mapped.error());
    example::print(miette::wrap_err(login(false), "failed to log in").error());
    example::print(miette::wrap_err(std::optional<int>(), "there is no user").error());

#if defined(__cpp_lib_expected)
    // C++23's std::expected works everywhere a Result does.
    std::expected<int, std::string> expected = std::unexpected("from std::expected");
    const std::expected<int, miette::Report> transformed = std::move(expected).transform_error(miette::into_diagnostic);
    example::print(transformed.error());
#endif

    // And out: a result::Error with the messages, or an exception.
    const miette::Report report = miette::report("the disk is full").wrap_err("failed to save");
    const result::Error error = report.into_result_error();
    std::cout << error << '\n';
    try {
        miette::report("the disk is full").wrap_err("failed to save").throw_();
    } catch (const miette::ReportException& e) {
        std::cout << "caught: " << e.what() << '\n';
    }
}
