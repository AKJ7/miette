// The output of the handlers, compared with that of Rust's miette for the diagnostics in tests/cases.

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS // getenv
#endif
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <miette/miette.hpp>

#include "support/case.hpp"

namespace {

std::filesystem::path directory() { return std::filesystem::path(__FILE__).parent_path() / "cases"; }

std::vector<std::string> case_names() {
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(directory())) {
        if (entry.path().extension() == ".txt") {
            names.push_back(entry.path().stem().string());
        }
    }
    std::ranges::sort(names);
    return names;
}

class Rendering : public testing::TestWithParam<std::string> {};

TEST_P(Rendering, IsThatOfMiette) {
    const std::filesystem::path path = directory() / (GetParam() + ".txt");
    std::ifstream file(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    const std::size_t end = std::min(text.find("---- graphical\n"), text.size());

    const std::string input = text.substr(0, end);
    const std::string actual = test::render_all(test::parse_case(input));
    if (std::getenv("MIETTE_UPDATE_SNAPSHOTS") != nullptr) {
        std::ofstream(path, std::ios::binary) << input << actual;
        return;
    }
    EXPECT_EQ(text.substr(end), actual);
}

INSTANTIATE_TEST_SUITE_P(Cases, Rendering, testing::ValuesIn(case_names()),
                         [](const auto& test_info) { return test_info.param; });

} // namespace
