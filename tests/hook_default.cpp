// set_hook after the first report. A program can only have one hook, so each case has a program of its own.

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include <miette/miette.hpp>

namespace {

TEST(HookDefault, IsSettledByTheFirstReport) {
    const miette::Report first = miette::report("first");
    const auto late = miette::set_hook([](miette::DiagnosticRef) { return std::make_unique<miette::JsonReportHandler>(); });
    EXPECT_TRUE(late.is_err());

    std::string expected;
    miette::MietteHandlerOpts().build().debug(first, expected);
    EXPECT_EQ(miette::render(first), expected);
    EXPECT_EQ(miette::render(miette::report("first")), expected);
}

} // namespace
