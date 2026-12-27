// Backtraces: when they are captured, and what they look like. These are made up, so that they are there in C++20 too;
// scripts/check-headers.sh tries a real std::stacktrace, with tests/headers/backtrace.cpp.

#include <gtest/gtest.h>

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

#include "../src/backtrace.hpp"

using miette::BacktraceFrame;
using miette::BacktraceStyle;

namespace {

bool has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

/** @brief A backtrace with the frames it is given. */
class Listed final : public miette::Backtrace {
public:
    explicit Listed(std::vector<BacktraceFrame> frames) : frames_(std::move(frames)) {}
    [[nodiscard]] std::size_t size() const noexcept override { return frames_.size(); }
    [[nodiscard]] BacktraceFrame frame(std::size_t index) const override { return frames_[index]; }

private:
    std::vector<BacktraceFrame> frames_;
};

std::string rendered(std::vector<BacktraceFrame> frames, BacktraceStyle style) {
    std::string out;
    miette::detail::append_backtrace(out, Listed(std::move(frames)), style);
    return out;
}

const std::vector<BacktraceFrame> frames{
    {"miette::Report::capture_handler()", "src/report.cpp", 9},
    {"std::unique_ptr<int> std::make_unique<int>()"},
    {"result::Result<int, miette::Report> miette::detail::f<app::X>(int (*)(int))"},
    {"miette::Result<int> app::parse<int>(std::vector<int, std::allocator<int> > const&)", "app.cpp", 12},
    {"decltype(auto) result::Result<int, int>::map<app::F>(app::F&&)"},
    {"app::X::operator()(miette::Report) const"},
    {"app::(anonymous namespace)::load(int)", "app.cpp", 30},
    {""},
    {"main", "app.cpp", 40},
    {"__libc_start_main"},
};

TEST(Backtrace, ShortHidesTheLibraries) {
    EXPECT_EQ(rendered(frames, BacktraceStyle::Short),
              "Backtrace:\n"
              "  0: miette::Result<int> app::parse<int>(std::vector<int, std::allocator<int> > const&)\n"
              "     at app.cpp:12\n"
              "  1: app::X::operator()(miette::Report) const\n"
              "  2: app::(anonymous namespace)::load(int)\n"
              "     at app.cpp:30\n"
              "  3: <unknown>\n"
              "  4: main\n"
              "     at app.cpp:40\n");
    EXPECT_EQ(rendered({{"app!miette::Report::msg+0x1F"}, {"app!app::f+0x2"}, {"app!main+0x3"}, {"KERNEL32!Start+0x1"}},
                       BacktraceStyle::Short),
              "Backtrace:\n  0: app!app::f+0x2\n  1: app!main+0x3\n");
    EXPECT_EQ(rendered({{"miette::report()"}}, BacktraceStyle::Short), "");
}

TEST(Backtrace, FullHasEverything) {
    const std::string text = rendered(frames, BacktraceStyle::Full);
    EXPECT_TRUE(has(text, "  0: miette::Report::capture_handler()\n     at src/report.cpp:9\n")) << text;
    EXPECT_TRUE(has(text, "9: __libc_start_main\n")) << text;
}

TEST(Backtrace, TheEnvironmentChooses) {
    const auto style = [](std::optional<std::string> miette, std::optional<std::string> rust) {
        return miette::detail::backtrace_style_of(
            [&](const char* name) { return std::string_view(name) == "MIETTE_BACKTRACE" ? miette : rust; });
    };
    EXPECT_EQ(style({}, {}), BacktraceStyle::Off);
    EXPECT_EQ(style("1", {}), BacktraceStyle::Short);
    EXPECT_EQ(style("full", "0"), BacktraceStyle::Full);
    EXPECT_EQ(style("0", "1"), BacktraceStyle::Off);
    EXPECT_EQ(style("", {}), BacktraceStyle::Off);
    EXPECT_EQ(style({}, "1"), BacktraceStyle::Short);
    EXPECT_EQ(style({}, "full"), BacktraceStyle::Full);
}

/** @brief Has every report made in the scope captured, with the style. */
class Capturing {
public:
    explicit Capturing(BacktraceStyle style) {
        miette::set_backtrace_style(style);
        miette::detail::register_backtraces(
            []() -> std::shared_ptr<const miette::Backtrace> { return std::make_shared<const Listed>(frames); });
    }
    Capturing(const Capturing&) = delete;
    Capturing& operator=(const Capturing&) = delete;
    ~Capturing() {
        miette::set_backtrace_style(BacktraceStyle::Off);
        miette::detail::register_backtraces(nullptr);
    }
};

TEST(Backtrace, IsWrittenAfterTheReport) {
    const std::string without = miette::render(miette::report("oops").wrap_err("wrapped"));
    EXPECT_FALSE(has(without, "Backtrace:"));
    const Capturing capturing(BacktraceStyle::Short);
    EXPECT_EQ(miette::backtrace_style(), BacktraceStyle::Short);
    const miette::Report report = miette::report("oops").wrap_err("wrapped");
    ASSERT_NE(report.node_backtrace(), nullptr);
    EXPECT_EQ(miette::render(report), without + '\n' + rendered(frames, BacktraceStyle::Short));
    EXPECT_EQ(std::format("{}", report), "wrapped");
    // A diagnostic that isn't in a report has no place where it was made.
    EXPECT_FALSE(has(miette::render(miette::MietteDiagnostic("x")), "Backtrace:"));
    // Other handlers don't write it: it would break JSON.
    std::string json;
    miette::JsonReportHandler().render_report(json, report);
    EXPECT_FALSE(has(json, "Backtrace"));
}

TEST(Backtrace, IsOnlyCapturedOnRequest) {
    {
        const Capturing capturing(BacktraceStyle::Off);
        EXPECT_EQ(miette::report("oops").node_backtrace(), nullptr);
    }
    miette::set_backtrace_style(BacktraceStyle::Full); // but nothing captures any
    EXPECT_EQ(miette::report("oops").node_backtrace(), nullptr);
    miette::set_backtrace_style(BacktraceStyle::Off);
}

} // namespace
