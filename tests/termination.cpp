// How a program ends: errors that main returns, panics and uncaught exceptions. In a program of its own, because it sets
// the hook, the panic handler and the terminate handler.

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <format>
#include <memory>
#include <optional>
#include <ostream>
#include <source_location>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include <miette/miette.hpp>

namespace {

/** @brief Reports that look the same on every terminal. */
const bool hook_is_set = miette::set_hook([](miette::DiagnosticRef) {
                             return std::make_unique<miette::GraphicalReportHandler>(
                                 miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor())
                                     .with_width(200)
                                     .with_links(false));
                         }).is_ok();

miette::Report bad_version() {
    return miette::report({.code = "cx::bad",
                           .help = "quote it",
                           .labels = {miette::LabeledSpan::at(miette::SourceSpan(4, 3), "this")}},
                          "bad version")
        .with_source_code(miette::NamedSource("cx.toml", "a = 1.0\n"));
}

constexpr const char* bad_version_text = R"(Error: cx::bad

  × bad version
   ╭─[cx.toml:1:5]
 1 │ a = 1.0
   ·     ─┬─
   ·      ╰── this
   ╰────
  help: quote it

)";

/** @brief What `f` writes to standard error. */
template <class F>
std::string printed(F&& f) {
    testing::internal::CaptureStderr();
    f();
    return testing::internal::GetCapturedStderr();
}

// --- exit statuses ------------------------------------------------------------------------------

struct UsageError {
    static constexpr int exit_code = 2;
    static constexpr const char* help = "see --help";
    [[nodiscard]] static std::string message() { return "unknown flag"; }
};
static_assert(miette::check_diagnostic<UsageError>());

struct ChildFailed {
    int status;
    [[nodiscard]] static std::string message() { return "the compiler failed"; }
    [[nodiscard]] std::optional<int> exit_code() const { return status > 0 ? std::optional(status) : std::nullopt; }
};
static_assert(miette::check_diagnostic<ChildFailed>());

/** @brief The status is that of another program, and not a part of the diagnostic. */
struct Unrelated {
    int exit_code = 9;
    [[nodiscard]] static std::string message() { return "it exited"; }
};
static_assert(miette::check_diagnostic<Unrelated>());

struct WithBase final : miette::DiagnosticBase {
    [[nodiscard]] std::string message() const override { return "with a base"; }
    [[nodiscard]] std::optional<int> exit_code() const override { return 7; }
};

struct Foreign {};

} // namespace

template <>
struct miette::diagnostic_traits<Foreign> {
    static std::string message(const Foreign& /*error*/) { return "foreign"; }
    static int exit_code(const Foreign& /*error*/) { return 5; }
};

namespace {

TEST(ExitCode, IsAPart) {
    const auto code = [](miette::DiagnosticRef d) { return d.exit_code(); };
    EXPECT_EQ(code(UsageError{}), 2);
    EXPECT_EQ(code(ChildFailed{3}), 3);
    EXPECT_EQ(code(ChildFailed{0}), std::nullopt);
    EXPECT_EQ(code(Unrelated{}), std::nullopt);
    EXPECT_EQ(code(WithBase{}), 7);
    EXPECT_EQ(code(Foreign{}), 5);
    EXPECT_EQ(code(miette::MietteDiagnostic("x")), std::nullopt);
    EXPECT_EQ(miette::Report(UsageError{}).wrap_err("failed").with_source_code("text").exit_code(), 2);
}

// --- main ---------------------------------------------------------------------------------------

TEST(Main, PrintsTheReport) {
    ASSERT_TRUE(hook_is_set);
    int status = -1;
    EXPECT_EQ(printed([&] { status = result::exit_code(miette::Result<>(miette::Err(bad_version()))); }),
              bad_version_text);
    EXPECT_EQ(status, 1);

    EXPECT_EQ(printed([&] { status = result::exit_code(miette::Result<int>(miette::Err(miette::report("oops")))); }),
              "Error:   × oops\n\n");
    EXPECT_EQ(printed([&] { status = result::exit_code(miette::Result<int>(miette::Ok(3))); }), "");
    EXPECT_EQ(status, 0);
}

TEST(Main, ExitsWithTheStatusOfTheDiagnostic) {
    int status = -1;
    const auto run = [](std::span<char*> /*args*/) -> miette::Result<> {
        return miette::Err(miette::Report(UsageError{}).wrap_err("cannot start"));
    };
    EXPECT_EQ(printed([&] { status = result::detail::run_main(run, 0, nullptr); }),
              "Error:   × cannot start\n  ╰─▶ unknown flag\n  help: see --help\n\n");
    EXPECT_EQ(status, 2);
}

TEST(Main, TakesADiagnosticThatIsNotInAReport) {
    int status = -1;
    const result::Result<int, UsageError> r = result::Err(UsageError{});
    EXPECT_EQ(printed([&] { status = result::exit_code(r); }), "Error:   × unknown flag\n  help: see --help\n\n");
    EXPECT_EQ(status, 2);
}

// `result` has its own rule for its own error.
TEST(Main, LeavesResultErrorAlone) {
    const result::Result<int, result::Error> r = result::Err(result::Error("plain"));
    const std::string text = printed([&] { EXPECT_EQ(result::exit_code(r), 1); });
    EXPECT_TRUE(text.starts_with("Error: plain\n")) << text; // the place can follow
}

// --- panics -------------------------------------------------------------------------------------

/** @brief A diagnostic that panics when it is printed. */
struct Panics {
    [[nodiscard]] static std::string message() {
        return result::Result<std::string, int>(result::Err(3)).unwrap();
    }
};

#if defined(__cpp_exceptions)

/** @brief `file:line:column` of the exception a panic throws. */
std::string place_of(const result::BadResultAccess& e) {
    return std::format("{}:{}:{}", e.location().file_name(), e.location().line(), e.location().column());
}

TEST(Panic, IsPrintedAndGoesOn) {
    miette::set_panic_hook();
    std::string place;
    const std::string text = printed([&] {
        try {
            static_cast<void>(result::Result<int, std::string>(result::Err(std::string("boom"))).unwrap());
        } catch (const result::BadResultAccess& e) {
            EXPECT_EQ(e.message(), "called `Result::unwrap()` on an `Err` value: \"boom\"");
            place = place_of(e);
        }
    });
    EXPECT_NE(place.find("termination.cpp:"), std::string::npos);
    EXPECT_EQ(text, "Error:   × Main thread panicked.\n  ├─▶ at " + place +
                        "\n  ╰─▶ called `Result::unwrap()` on an `Err` value: \"boom\"\n\n");
}

TEST(Panic, ShowsTheReportInFull) {
    miette::set_panic_hook();
    const std::string text = printed([] {
        EXPECT_THROW(miette::Result<>(miette::Err(bad_version())).unwrap(), result::BadResultAccess);
    });
    EXPECT_NE(text.find(R"(
  ╰─▶ called `Result::unwrap()` on an `Err` value: cx::bad
      
        × bad version
         ╭─[cx.toml:1:5]
       1 │ a = 1.0
         ·     ─┬─
         ·      ╰── this
         ╰────
        help: quote it
)"),
              std::string::npos)
        << text;
}

TEST(Panic, WhilePrintingIsNotPrinted) {
    miette::set_panic_hook();
    const std::string text = printed([] {
        EXPECT_THROW(static_cast<void>(miette::Result<>(miette::Err(Panics{})).expect("needed")), result::BadResultAccess);
    });
    // The first panic is that of the message, which `expect` asks for.
    EXPECT_NE(text.find("called `Result::unwrap()` on an `Err` value: 3"), std::string::npos) << text;
    EXPECT_EQ(text.find("needed"), std::string::npos) << text;
}

// --- uncaught exceptions ------------------------------------------------------------------------

/** @brief Matches an output that is exactly the text, with any line ends. */
class Prints {
public:
    using is_gtest_matcher = void;

    explicit Prints(std::string text) : text_(std::move(text)) {}

    bool MatchAndExplain(std::string output, std::ostream* /*listener*/) const {
        std::erase(output, '\r');
        return output == text_;
    }
    void DescribeTo(std::ostream* out) const { *out << "is:\n" << text_; }
    void DescribeNegationTo(std::ostream* out) const { *out << "isn't:\n" << text_; }

private:
    std::string text_;
};

/** @brief Runs `f` where nothing catches what it throws: GoogleTest would. */
template <class F>
void run_uncaught(F&& f) {
    // The handlers are set in the thread: with MSVC, every thread has its own.
    std::thread([&f] {
        // Runs after the library's, so what it writes shows where that stopped.
        std::set_terminate([] {
            std::fputs("the other handler\n", stderr);
            std::abort();
        });
        miette::set_panic_hook();
        miette::set_panic_hook(); // twice is as good as once
        std::forward<F>(f)();
    }).join();
}

constexpr const char* uncaught_bad_version = R"(Error: cx::bad

  × uncaught exception
  ╰─▶ bad version
   ╭─[cx.toml:1:5]
 1 │ a = 1.0
   ·     ─┬─
   ·      ╰── this
   ╰────
  help: quote it

the other handler
)";

TEST(TerminationDeathTest, PrintsTheReportOfAnException) {
    EXPECT_DEATH(run_uncaught([] { bad_version().throw_(); }), Prints(uncaught_bad_version));
    EXPECT_DEATH(run_uncaught([] { miette::Result<>(miette::Err(bad_version())).unwrap_or_throw(); }),
                 Prints(uncaught_bad_version));
}

TEST(TerminationDeathTest, PrintsOtherExceptions) {
    EXPECT_DEATH(run_uncaught([] { throw std::runtime_error("what it says"); }),
                 Prints("Error:   × uncaught exception\n  ╰─▶ what it says\n\nthe other handler\n"));
    EXPECT_DEATH(run_uncaught([] { throw 3; }),
                 Prints("Error:   × uncaught exception\n  ╰─▶ unknown exception\n\nthe other handler\n"));
}

TEST(TerminationDeathTest, PrintsAPanicOnce) {
    EXPECT_DEATH(run_uncaught([] { result::panic("no more", std::source_location()); }),
                 Prints("Error:   × Main thread panicked.\n  ├─▶ at :0:0\n  ╰─▶ no more\n\nthe other handler\n"));
}

TEST(TerminationDeathTest, SaysNothingWithoutAnException) {
    EXPECT_DEATH(run_uncaught([] { std::terminate(); }), Prints("the other handler\n"));
}

#endif

} // namespace
