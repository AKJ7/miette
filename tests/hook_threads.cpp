// set_hook while other threads make reports: for the thread sanitizer.

#include <gtest/gtest.h>

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <miette/miette.hpp>

namespace {

TEST(HookThreads, OneHookWins) {
    std::atomic<int> installed = 0;
    std::atomic<int> json = 0;
    constexpr int reports = 200;
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] {
            if (i % 2 == 0) {
                installed += miette::set_hook([](miette::DiagnosticRef) {
                                 return std::make_unique<miette::JsonReportHandler>();
                             }).is_ok()
                                 ? 1
                                 : 0;
            }
            for (int n = 0; n < reports; ++n) {
                json += miette::render(miette::report("message")).starts_with('{') ? 1 : 0;
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    EXPECT_LE(installed, 1);
    EXPECT_EQ(json, installed == 1 ? 8 * reports : 0); // every report has the hook that won
}

} // namespace
