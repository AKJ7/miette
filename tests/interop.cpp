// Other errors as reports: result, std::expected, error codes, exceptions, and back.

#include <gtest/gtest.h>

#include <exception>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>
#include <version>
#if defined(__cpp_lib_expected)
#include <expected>
#endif

#include <miette/miette.hpp>
#include <result/option.hpp>

#include "support/types.hpp"

using miette::DiagnosticRef;
using miette::into_diagnostic;
using miette::Report;
using test::BadVersion;
using test::OnlyMessage;

namespace {

enum class Kind { None, Network };

/** @brief An error with a formatter, and nothing of a diagnostic. */
struct Formattable {
    int line;
};

/** @brief An error without any text. */
struct Opaque {};

using Strings = std::vector<std::string>;

Strings messages(const Report& report) {
    Strings result;
    for (const DiagnosticRef d : report.chain()) {
        result.push_back(d.message());
    }
    return result;
}

BadVersion bad_version() { return {miette::NamedSource("cx.toml", std::string("version = 1.0")), {10, 3}}; }

/** @brief A function that fails with an `E`, called with `?`. */
template <class E>
miette::Result<int> propagate(E error) {
    RESULT_TRY_ASSIGN(int value, (result::Result<int, E>(result::in_place_err, std::move(error))));
    return miette::Ok(value);
}

} // namespace

template <>
struct std::formatter<Formattable> : std::formatter<std::string> {
    auto format(const Formattable& e, std::format_context& context) const {
        return std::formatter<std::string>::format("line " + std::to_string(e.line), context);
    }
};

static_assert(!std::is_invocable_v<miette::IntoDiagnostic, Opaque>);
static_assert(!std::is_convertible_v<Report, result::Error>);

namespace {

// --- ? ------------------------------------------------------------------------------------------

TEST(Propagate, KeepsDiagnosticsWhole) {
    const auto r = propagate(bad_version());
    ASSERT_TRUE(r.is_err());
    EXPECT_TRUE(r.error().is<BadVersion>());
    EXPECT_EQ(r.error().labels().size(), 1U);
}

TEST(Propagate, PassesReportsOn) {
    const auto r = propagate(Report(OnlyMessage{}).wrap_err("context"));
    EXPECT_EQ(messages(r.error()), (Strings{"context", "only a message"}));
}

TEST(Propagate, TakesResultErrors) {
    const auto r = propagate(result::Error("inner").context("middle").context("outer").with_note("close failed"));
    EXPECT_EQ(messages(r.error()), (Strings{"outer", "middle", "inner"}));
    EXPECT_EQ(test::related_messages(r.error()), Strings{"close failed"});
    EXPECT_FALSE(r.error().diagnostic_source().has_value());
    ASSERT_TRUE(r.error().is<result::Error>());
    EXPECT_EQ(r.error().downcast_ref<result::Error>()->root_cause(), "inner");
    EXPECT_NE(r.error().location().line(), 0U);
}

TEST(Propagate, KeepsTheKindAndTheOriginal) {
    const auto kind = propagate(result::BasicError<Kind>(Kind::Network, "down"));
    EXPECT_EQ(kind.error().downcast_ref<result::BasicError<Kind>>()->kind(), Kind::Network);
    const auto original = propagate(result::Error::from(Formattable{3}));
    EXPECT_EQ(original.error().downcast_ref<result::Error>()->downcast<Formattable>()->line, 3);
}

TEST(Propagate, TakesAMovedFromResultError) {
    result::Error error("gone");
    const result::Error taken = std::move(error);
    EXPECT_EQ(messages(Report(std::move(error))), Strings{""}); // NOLINT(bugprone-use-after-move)
}

TEST(Propagate, TakesErrorCodes) {
    const std::error_code code = std::make_error_code(std::errc::no_such_file_or_directory);
    const auto r = propagate(code);
    EXPECT_EQ(r.error().message(), code.message());
    EXPECT_EQ(r.error().code(), "generic::" + std::to_string(code.value()));
    EXPECT_EQ(*r.error().downcast_ref<std::error_code>(), code);
}

TEST(Propagate, TakesErrorEnums) {
    const auto condition = propagate(std::errc::timed_out);
    EXPECT_EQ(condition.error().message(), std::make_error_code(std::errc::timed_out).message());
    EXPECT_EQ(condition.error().code(), "generic::" + std::to_string(static_cast<int>(std::errc::timed_out)));
    EXPECT_EQ(*condition.error().downcast_ref<std::errc>(), std::errc::timed_out);
    const auto code = propagate(std::io_errc::stream);
    EXPECT_EQ(code.error().code(), "iostream::" + std::to_string(static_cast<int>(std::io_errc::stream)));
    EXPECT_TRUE(code.error().is<std::io_errc>());
}

TEST(Propagate, TakesExceptions) {
    const auto r = propagate(std::runtime_error("boom"));
    EXPECT_EQ(r.error().message(), "boom");
    EXPECT_TRUE(r.error().is<std::runtime_error>());
}

TEST(Propagate, TakesTexts) {
    EXPECT_EQ(propagate(std::string("text")).error().message(), "text");
    EXPECT_EQ(propagate(std::string("text")).error().downcast_ref<std::string>()->size(), 4U);
    EXPECT_EQ(propagate(42).error().message(), "42");
    const auto r = propagate(Formattable{7});
    EXPECT_EQ(r.error().message(), "line 7");
    EXPECT_EQ(r.error().downcast_ref<Formattable>()->line, 7);
}

TEST(Propagate, ErrConverts) {
    const miette::Result<int> diagnostic = miette::Err(bad_version());
    const miette::Result<int> text = miette::Err(std::string("text"));
    EXPECT_TRUE(diagnostic.error().is<BadVersion>());
    EXPECT_EQ(text.error().message(), "text");
}

// result's own conversions still go to result::Error.
result::Result<int, result::Error> into_error() {
    RESULT_TRY_VOID(result::from_errc(std::errc::timed_out).map_err(into_diagnostic).map_err([](const Report& r) {
        return r.into_result_error();
    }));
    return result::Ok(1);
}

TEST(Propagate, DoesNotDisturbResultError) {
    EXPECT_EQ(into_error().error().message(), std::make_error_code(std::errc::timed_out).message());
    const result::Result<int, result::Error> r = result::Err(std::runtime_error("boom"));
    EXPECT_EQ(r.error().message(), "boom");
}

// --- into_diagnostic ----------------------------------------------------------------------------

TEST(IntoDiagnostic, MapsErrors) {
    result::Result<int, std::errc> r = result::Err(std::errc::timed_out);
    const miette::Result<int> mapped = std::move(r).map_err(into_diagnostic);
    EXPECT_TRUE(mapped.error().is<std::errc>());
    EXPECT_TRUE(into_diagnostic(bad_version()).is<BadVersion>());
}

// --- context ------------------------------------------------------------------------------------

TEST(Context, MemberKeepsDiagnostics) {
    result::Result<int, BadVersion> r = result::Err(bad_version());
    const auto wrapped = std::move(r).context("failed to load");
    static_assert(std::is_same_v<decltype(wrapped), const miette::Result<int>>);
    EXPECT_EQ(messages(wrapped.error()), (Strings{"failed to load", "the version must be a string"}));
    EXPECT_EQ(wrapped.error().labels().size(), 1U);
}

TEST(Context, MemberWrapsReports) {
    miette::Result<void> r = miette::Err(OnlyMessage{});
    const miette::Result<void> wrapped = std::move(r).with_context([] { return "outer"; });
    EXPECT_EQ(messages(wrapped.error()), (Strings{"outer", "only a message"}));
}

TEST(WrapErr, WrapsAnyResult) {
    result::Result<int, std::error_code> r = result::Err(std::make_error_code(std::errc::timed_out));
    const miette::Result<int> wrapped = miette::wrap_err(std::move(r), "outer");
    EXPECT_EQ(messages(wrapped.error()).at(0), "outer");
    EXPECT_TRUE(wrapped.error().is<std::error_code>());
}

TEST(WrapErr, KeepsValues) {
    bool called = false;
    result::Result<std::unique_ptr<int>, OnlyMessage> r = result::Ok(std::make_unique<int>(5));
    miette::Result<std::unique_ptr<int>> wrapped = miette::wrap_err_with(std::move(r), [&] {
        called = true;
        return "outer";
    });
    EXPECT_EQ(**wrapped, 5);
    EXPECT_FALSE(called);
    EXPECT_TRUE(miette::wrap_err(miette::Result<void>(miette::Ok()), "outer").is_ok());
}

TEST(WrapErr, NamesWhatIsMissing) {
    const miette::Result<int> missing = miette::wrap_err(std::optional<int>(), "no port");
    EXPECT_EQ(messages(missing.error()), Strings{"no port"});
    EXPECT_EQ(missing.error().location().line(), __LINE__ - 2);
    EXPECT_EQ(miette::wrap_err_with(std::optional(8), [] { return "no port"; }).unwrap(), 8);
    EXPECT_TRUE(miette::wrap_err(result::Option<int>(result::None), "no port").is_err());
}

// --- std::expected ------------------------------------------------------------------------------

#if defined(__cpp_lib_expected)

miette::Result<int> from_expected(std::expected<int, std::string> e) {
    RESULT_TRY_ASSIGN(int value, std::move(e));
    return miette::Ok(value);
}

TEST(Expected, Converts) {
    EXPECT_EQ(from_expected(3).unwrap(), 3);
    EXPECT_EQ(from_expected(std::unexpected("bad")).error().message(), "bad");
    const std::expected<int, Report> e =
        std::expected<int, std::error_code>(std::unexpect, std::make_error_code(std::errc::timed_out))
            .transform_error(into_diagnostic);
    EXPECT_TRUE(e.error().is<std::error_code>());
    const miette::Result<void> wrapped =
        miette::wrap_err(std::expected<void, std::string>(std::unexpect, "inner"), "outer");
    EXPECT_EQ(messages(wrapped.error()), (Strings{"outer", "inner"}));
}

#endif

// --- out ----------------------------------------------------------------------------------------

TEST(IntoResultError, KeepsMessagesAndLocation) {
    const Report report = miette::report("inner").wrap_err("middle").wrap_err("outer");
    const result::Error error = report.into_result_error();
    EXPECT_EQ(error.to_string(), "outer: middle: inner");
    EXPECT_EQ(error.location().line(), report.location().line());
}

TEST(Exceptions, BecomeReports) {
    EXPECT_EQ(miette::try_call([](int x) { return x + 1; }, 1).unwrap(), 2);
    EXPECT_TRUE(miette::try_call([] {}).is_ok());

    const auto plain = miette::try_call([]() -> int { throw std::runtime_error("boom"); });
    EXPECT_EQ(plain.error().message(), "boom");
    EXPECT_FALSE(plain.error().code().has_value());
    ASSERT_TRUE(plain.error().is<std::exception_ptr>());
    EXPECT_THROW(std::rethrow_exception(*plain.error().downcast_ref<std::exception_ptr>()), std::runtime_error);

    const auto system =
        miette::try_call([] { throw std::system_error(std::make_error_code(std::errc::timed_out), "read"); });
    EXPECT_EQ(system.error().code(), "generic::" + std::to_string(static_cast<int>(std::errc::timed_out)));
    EXPECT_EQ(miette::try_call([] { throw 1; }).error().message(), "unknown exception");
}

TEST(Exceptions, CarryReports) {
    const auto fail = [] { Report(bad_version()).wrap_err("outer").throw_(); };
    try {
        fail();
        FAIL();
    } catch (const miette::ReportException& e) {
        const miette::ReportException copy = e;
        EXPECT_STREQ(copy.what(), "outer: the version must be a string");
        EXPECT_EQ(&copy.report(), &e.report());
    }
    const auto caught = miette::try_call(fail);
    EXPECT_TRUE(caught.error().is<BadVersion>());
    EXPECT_EQ(caught.error().labels().size(), 1U);
    EXPECT_EQ(messages(caught.error()).size(), 2U);
}

// The standard library of MSVC copies an exception to keep it, and one that can't be copied byte by byte.
TEST(Exceptions, OfUnwrapOrThrowCanBeKept) {
    static_assert(std::is_copy_constructible_v<result::ErrorException<Report>>);
    const auto fail = [] { miette::Result<>(miette::Err(Report(bad_version()))).unwrap_or_throw(); };
    std::exception_ptr kept;
    try {
        fail();
        FAIL();
    } catch (...) {
        kept = std::current_exception();
    }
    try {
        std::rethrow_exception(kept);
    } catch (const result::ErrorException<Report>& e) {
        const result::ErrorException<Report> copy = e;
        EXPECT_TRUE(copy.error().is<BadVersion>());
        EXPECT_EQ(&copy.error(), &e.error());
    }
    try {
        std::rethrow_exception(kept);
    } catch (result::ErrorException<Report>& e) {
        EXPECT_TRUE(std::move(e).error().is<BadVersion>());
    }
    EXPECT_NE(miette::try_call(fail).error().message().find("the version must be a string"), std::string::npos);
}

} // namespace
