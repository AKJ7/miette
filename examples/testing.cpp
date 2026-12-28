// Testing the errors of a program with <miette/testing.hpp>. This program is a small test suite.
//
//   cx run --example testing

#include <cstddef>
#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <miette/miette.hpp>
#include <miette/testing.hpp>

namespace {

// The code under test.
miette::Result<std::string> version_of(const std::string& text) {
    const std::size_t start = text.find("version = ") + 10;
    if (text[start] != '"') {
        return miette::Err(miette::make_diagnostic("the version must be a string")
                               .with_code("manifest::bad_version")
                               .with_help("quote it")
                               .with_source_code(miette::NamedSource("cx.toml", text))
                               .with_label(miette::LabeledSpan::at({start, text.size() - start}, "this is a number")));
    }
    return miette::Ok(text.substr(start + 1, text.size() - start - 2));
}

using namespace miette::matchers;
using testing::AllOf;
using testing::HasSubstr;

TEST(Version, MustBeAString) {
    EXPECT_THAT(version_of("version = \"1.0\""), IsOk("1.0"));
    EXPECT_THAT(version_of("version = 1.0"), IsErr(AllOf(HasCode("manifest::bad_version"),
                                                         HasLabel(10, 3, HasSubstr("a number")), // by its place
                                                         HasLabelOn("1.0"))));                  // or by the text under it
}

TEST(Version, LooksLikeThis) {
    // The same on every terminal, whatever the hook and the environment say.
    EXPECT_EQ(miette::testing::render(version_of("version = 1.0").unwrap_err()), R"(manifest::bad_version

  × the version must be a string
   ╭─[cx.toml:1:11]
 1 │ version = 1.0
   ·           ─┬─
   ·            ╰── this is a number
   ╰────
  help: quote it
)");
}

} // namespace

int main(int argc, char** argv) {
    testing::GTEST_FLAG(print_time) = false;
    testing::InitGoogleMock(&argc, argv);
    return RUN_ALL_TESTS();
}
