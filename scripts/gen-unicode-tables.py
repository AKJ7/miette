#!/usr/bin/env python3
"""Writes src/unicode/tables.cpp from the Unicode Character Database.

    scripts/gen-unicode-tables.py [DATA_DIR]

Reads DATA_DIR/<version>/<file>.txt (default target/ucd), and downloads the files that aren't there.
The generated file is committed, so building the library needs neither Python nor the network.

The versions are those of the crates Rust's miette 7.6.0 is locked to: a newer version would change
some widths, and so what is rendered. Widths follow unicode-width 0.1.14 (Unicode 15.1), line break
classes unicode-linebreak 0.1.5 (Unicode 15.0).
"""

import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "src" / "unicode" / "tables.cpp"
WIDTH_VERSION = "15.1.0"
LINE_BREAK_VERSION = "15.0.0"
LAST = 0x10FFFF

# Characters without a width that no property gives: vowel signs that decompose into marks, Arabic and
# Syriac signs around other letters, and DEVANAGARI CARET.
ZERO_WIDTH = {0x0CC0, 0x0CC7, 0x0CC8, 0x0CCA, 0x0CCB, 0x1B3B, 0x1B3D, 0x1B43, 0x070F, 0x0605, 0x0890, 0x0891,
              0x08E2, 0xA8FA}

# The order of the enumerations in src/unicode/tables.hpp.
GRAPHEME_CLASSES = ["Other", "CR", "LF", "Control", "Extend", "ZWJ", "Regional_Indicator", "Prepend",
                    "SpacingMark", "L", "V", "T", "LV", "LVT", "ExtendedPictographic", "Consonant",
                    "ExtendLinker", "ExtendIndic"]
LINE_BREAK_CLASSES = ["BK", "CR", "LF", "CM", "NL", "SG", "WJ", "ZW", "GL", "SP", "ZWJ", "B2", "BA", "BB",
                      "HY", "CB", "CL", "CP", "EX", "IN", "NS", "OP", "QU", "IS", "NU", "PO", "PR", "SY",
                      "AI", "AL", "CJ", "EB", "EM", "H2", "H3", "HL", "ID", "JL", "JV", "JT", "RI", "SA", "XX"]


def read(data, version, name):
    """The lines of a data file, downloaded if it isn't in `data`."""
    path = data / version / name.rsplit("/", 1)[-1]
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(f"https://www.unicode.org/Public/{version}/ucd/{name}") as response:
            path.write_bytes(response.read())
    return path.read_text(encoding="utf-8").splitlines()


def properties(lines):
    """The (first, last, fields) of each line of a data file."""
    for line in lines:
        fields = [field.strip() for field in line.split("#", 1)[0].split(";")]
        if match := re.fullmatch(r"([0-9A-F]+)(?:\.\.([0-9A-F]+))?", fields[0]):
            yield int(match[1], 16), int(match[2] or match[1], 16), fields[1:]


def members(lines, *wanted):
    """The code points whose property is `wanted`, such as ("InCB", "Linker")."""
    return {c for first, last, fields in properties(lines) if tuple(fields[: len(wanted)]) == wanted
            for c in range(first, last + 1)}


def widths(data):
    """The columns of each code point, as unicode-width counts them for a single character."""
    result = [1] * (LAST + 1)
    for first, last, (value, *_) in properties(read(data, WIDTH_VERSION, "EastAsianWidth.txt")):
        if value in ("W", "F"):
            result[first : last + 1] = [2] * (last - first + 1)
    derived = read(data, WIDTH_VERSION, "DerivedCoreProperties.txt")
    hangul = read(data, WIDTH_VERSION, "HangulSyllableType.txt")
    prepend = members(read(data, WIDTH_VERSION, "auxiliary/GraphemeBreakProperty.txt"), "Prepend")
    prepend -= members(read(data, WIDTH_VERSION, "PropList.txt"), "Prepended_Concatenation_Mark")
    zero = members(derived, "Default_Ignorable_Code_Point") | members(derived, "Grapheme_Extend") | prepend
    zero |= members(hangul, "V") | members(hangul, "T")  # the later parts of a syllable
    zero |= ZERO_WIDTH
    zero -= {0x115F, 0x2D7F}  # HANGUL CHOSEONG FILLER, TIFINAGH CONSONANT JOINER: visible on their own
    for c in zero:
        result[c] = 0
    result[0x17A4] = 2  # KHMER INDEPENDENT VOWEL QAA, drawn as two letters
    result[0x17D8] = 3  # KHMER SIGN BEYYAL, drawn as three
    for c in [*range(0x20), *range(0x7F, 0xA0)]:
        result[c] = 0
    return result


def grapheme_classes(data):
    """The Grapheme_Cluster_Break of each code point, combined with the properties of rules 9c and 11."""
    result = [0] * (LAST + 1)
    for first, last, (value, *_) in properties(read(data, WIDTH_VERSION, "auxiliary/GraphemeBreakProperty.txt")):
        result[first : last + 1] = [GRAPHEME_CLASSES.index(value)] * (last - first + 1)
    derived = read(data, WIDTH_VERSION, "DerivedCoreProperties.txt")
    for c in members(read(data, WIDTH_VERSION, "emoji/emoji-data.txt"), "Extended_Pictographic"):
        assert result[c] == 0
        result[c] = GRAPHEME_CLASSES.index("ExtendedPictographic")
    for c in members(derived, "InCB", "Consonant"):
        assert result[c] == 0
        result[c] = GRAPHEME_CLASSES.index("Consonant")
    for value, name in (("Linker", "ExtendLinker"), ("Extend", "ExtendIndic")):
        for c in members(derived, "InCB", value):
            if result[c] == GRAPHEME_CLASSES.index("Extend"):
                result[c] = GRAPHEME_CLASSES.index(name)
    return result


def line_break_classes(data):
    """The Line_Break class of each code point."""
    result = [LINE_BREAK_CLASSES.index("XX")] * (LAST + 1)
    # The classes of unassigned code points, from the header of LineBreak.txt.
    for first, last in ((0x3400, 0x4DBF), (0x4E00, 0x9FFF), (0xF900, 0xFAFF), (0x1F000, 0x1FAFF),
                        (0x1FC00, 0x1FFFD), (0x20000, 0x2FFFD), (0x30000, 0x3FFFD)):
        result[first : last + 1] = [LINE_BREAK_CLASSES.index("ID")] * (last - first + 1)
    result[0x20A0:0x20D0] = [LINE_BREAK_CLASSES.index("PR")] * 0x30
    for first, last, (value, *_) in properties(read(data, LINE_BREAK_VERSION, "LineBreak.txt")):
        result[first : last + 1] = [LINE_BREAK_CLASSES.index(value)] * (last - first + 1)
    return result


def alphanumeric(data):
    """Whether each code point is what Rust's char::is_alphanumeric accepts: Alphabetic or a number."""
    result = [0] * (LAST + 1)
    found = members(read(data, WIDTH_VERSION, "DerivedCoreProperties.txt"), "Alphabetic")
    for category in ("Nd", "Nl", "No"):
        found |= members(read(data, WIDTH_VERSION, "extracted/DerivedGeneralCategory.txt"), category)
    for c in found:
        result[c] = 1
    return result


def table(name, comment, values, default):
    """A C++ array of the ranges of `values` that aren't `default`."""
    ranges = []
    for c, value in enumerate(values):
        if value == default:
            continue
        if ranges and ranges[-1][1] == c - 1 and ranges[-1][2] == value:
            ranges[-1][1] = c
        else:
            ranges.append([c, c, value])
    lines, line = [], "   "
    for first, last, value in ranges:
        item = f" {{0x{first:X}, 0x{last:X}, {value}}},"
        if len(line) + len(item) > 120:
            lines.append(line)
            line = "   "
        line += item
    lines.append(line)
    body = "\n".join(lines)
    return (f"/** @brief {comment} */\nconstexpr Range {name}[] = {{\n{body}\n}};\n")


def main():
    data = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "target" / "ucd"
    OUTPUT.write_text(f"""\
/**
 * @file tables.cpp
 * @brief The Unicode properties of the characters. Generated by scripts/gen-unicode-tables.py: don't
 * edit it.
 *
 * Unicode {WIDTH_VERSION}, and {LINE_BREAK_VERSION} for the line break classes. The data is
 * Copyright (c) Unicode, Inc., under https://www.unicode.org/license.txt.
 */
#include "tables.hpp"

#include <algorithm>
#include <iterator>
#include <span>

namespace miette::unicode {{
namespace {{

/** @brief The characters `first` to `last`, which all have `value`. */
struct Range {{
    char32_t first;
    char32_t last;
    unsigned char value;
}};

{table("width_ranges", "The characters that aren't one column wide.", widths(data), 1)}
{table("grapheme_ranges", "The characters with a `GraphemeClass` other than `Other`.", grapheme_classes(data), 0)}
{table("line_break_ranges", "The characters with a `LineBreakClass` other than `XX`.", line_break_classes(data), LINE_BREAK_CLASSES.index("XX"))}
{table("alphanumeric_ranges", "The letters and numbers.", alphanumeric(data), 0)}
/** @brief The value of `c` in a sorted table, or `fallback` when it isn't in it. */
unsigned char find(std::span<const Range> ranges, char32_t c, unsigned char fallback) noexcept {{
    const auto it = std::ranges::lower_bound(ranges, c, {{}}, &Range::last);
    return it != ranges.end() && it->first <= c ? it->value : fallback;
}}

}} // namespace

std::size_t char_width(char32_t c) noexcept {{
    if (c >= 0x20 && c < 0x7F) {{ // most text
        return 1;
    }}
    return find(width_ranges, c, 1);
}}

GraphemeClass grapheme_class(char32_t c) noexcept {{ return static_cast<GraphemeClass>(find(grapheme_ranges, c, 0)); }}

LineBreakClass line_break_class(char32_t c) noexcept {{
    return static_cast<LineBreakClass>(find(line_break_ranges, c, static_cast<unsigned char>(LineBreakClass::XX)));
}}

bool is_alphanumeric(char32_t c) noexcept {{ return find(alphanumeric_ranges, c, 0) != 0; }}

}} // namespace miette::unicode
""", encoding="utf-8")


if __name__ == "__main__":
    main()
