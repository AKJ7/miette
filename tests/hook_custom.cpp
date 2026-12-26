// set_hook before the first report. A program can only have one hook, so each case has a program of its own.

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include <miette/miette.hpp>

namespace {

TEST(HookCustom, IsUsedForEveryReport) {
    std::string seen;
    const auto hook = [&seen](miette::DiagnosticRef d) -> std::unique_ptr<miette::ReportHandler> {
        seen += d.message() + ';';
        if (d.message() == "no handler") {
            return nullptr;
        }
        return std::make_unique<miette::JsonReportHandler>();
    };
    EXPECT_TRUE(miette::set_hook(hook).is_ok());

    const miette::Report report = miette::report("one").wrap_err("two").with_source_code("text");
    EXPECT_EQ(seen, "one;"); // once, when it was made
    EXPECT_TRUE(miette::render(report).starts_with("{\"message\": \"two\"")) << miette::render(report);

    // Without a handler from the hook, there is the default one.
    EXPECT_NE(miette::render(miette::report("no handler")).find(" no handler\n"), std::string::npos);

    const auto again = miette::set_hook(hook);
    ASSERT_TRUE(again.is_err());
    EXPECT_EQ(miette::DiagnosticRef(again.error()).message(),
              "cannot install provided ErrorHook, a hook has already been installed");
}

} // namespace
