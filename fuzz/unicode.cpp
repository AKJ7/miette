// Random bytes through everything that measures or cuts text: no crash, no endless loop, and results that agree.
//
//   cx fuzz run unicode --time 60

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "../src/term/terminal.hpp"
#include "../src/unicode/text.hpp"
#include "../src/wrap/wrap.hpp"

namespace {

namespace unicode = miette::unicode;
namespace wrap = miette::wrap;

void require(bool condition) {
    if (!condition) {
        std::abort();
    }
}

/** @brief The text without the spaces and line ends, which wrapping may move. */
std::string solid(std::string_view text) {
    std::string result;
    for (const char c : text) {
        if (c != ' ' && c != '\n') {
            result += c;
        }
    }
    return result;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 2) {
        return 0;
    }
    const std::size_t width = data[0] % 100U;
    const unsigned flags = data[1];
    const std::string_view bytes(reinterpret_cast<const char*>(data) + 2, size - 2);

    // Decoding always goes forward, and replacing what isn't UTF-8 leaves nothing to replace.
    for (std::size_t i = 0; i < bytes.size();) {
        const unicode::Decoded d = unicode::decode(bytes, i);
        require(d.size > 0 && d.size <= bytes.size() - i);
        i += d.size;
    }
    const std::string text = unicode::to_valid(bytes);
    require(unicode::to_valid(text) == text);
    require(miette::term::to_utf16(bytes) == miette::term::to_utf16(text));

    for (std::size_t i = 0; i < bytes.size();) {
        const std::size_t next = unicode::next_grapheme(bytes, i);
        require(next > i && next <= bytes.size());
        i = next;
    }
    std::size_t previous = 0;
    for (const std::size_t at : unicode::line_breaks(text)) {
        require(at > previous && at <= text.size());
        previous = at;
    }
    static_cast<void>(unicode::string_width(bytes));
    static_cast<void>(unicode::display_width(bytes, width % 9, 3));

    const wrap::Options options{
        .width = width,
        .initial_indent = (flags & 1U) != 0 ? "* " : "",
        .subsequent_indent = (flags & 1U) != 0 ? "  " : "",
        .break_words = (flags & 2U) != 0,
        .word_separator = (flags & 4U) != 0 ? miette::WordSeparator::AsciiSpace : miette::WordSeparator::UnicodeBreakProperties,
        .word_splitter = (flags & 8U) != 0 ? miette::WordSplitter::NoHyphenation : miette::WordSplitter::HyphenSplitter,
    };
    const std::string filled = wrap::fill(text, options);
    require(unicode::to_valid(filled) == filled);
    if ((flags & 1U) == 0) {
        require(solid(filled) == solid(text));
    }
    static_cast<void>(wrap::fill(bytes, options));
    static_cast<void>(wrap::indent(bytes, options));
    return 0;
}
