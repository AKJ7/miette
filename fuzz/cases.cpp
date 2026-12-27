// Changes the rendering cases of the tests, which begin where the interesting diagnostics are: no crash, no endless
// loop, and always UTF-8.
//
//   mkdir -p target/fuzz/corpus/cases
//   cx fuzz run cases --time 60 -- "$PWD/target/fuzz/corpus/cases" "$PWD/tests/cases"
//
// libFuzzer writes what it finds into the first directory, so tests/cases mustn't be that.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>

#include <miette/miette.hpp>

#include "../src/unicode/text.hpp"
#include "../tests/support/case.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    std::string_view text(reinterpret_cast<const char*>(data), size);
    text = text.substr(0, text.find("---- graphical\n"));
    // A width or a number of context lines can be anything, and so can a tab, but that only fills the memory.
    test::Case c;
    try {
        c = test::parse_case(text);
        for (const auto& [key, value] : c.options) {
            if (key == "tab_width" && std::stoull(value) > 1000) {
                return 0;
            }
        }
        const std::string all = test::render_all(c);
        if (miette::unicode::to_valid(all) != all) {
            std::abort();
        }
    } catch (const std::exception&) { // the case is malformed
        return -1;
    }
    return 0;
}
