#!/usr/bin/env python3
"""Draws the pictures of the README, docs/assets/showcase-*.svg, from examples/expected/showcase.txt.

    scripts/gen-showcase.py            write them
    scripts/gen-showcase.py --check    fail if they aren't up to date

scripts/check-docs.sh checks that the text is what the example `showcase` prints. The lines are shapes and each word has its
place, so the pictures fit together with every font.
"""

import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape

ROOT = Path(__file__).resolve().parent.parent
CELL, LINE, FONT, PAD = 8.4, 20, 14, 20
COLUMNS = 74  # the same for all pictures, so that their text has one size

# GitHub's colors for a terminal: the background, the frame, text, dimmed text, and the colors 30 to 37 and 90.
THEMES = {
    "dark": {"back": "#0d1117", "frame": "#30363d", "text": "#e6edf3", "dim": "#8b949e", 31: "#ff7b72", 32: "#3fb950",
             33: "#d29922", 34: "#58a6ff", 35: "#d2a8ff", 36: "#39c5cf", 90: "#8b949e"},
    "light": {"back": "#ffffff", "frame": "#d0d7de", "text": "#1f2328", "dim": "#59636e", 31: "#cf222e", 32: "#116329",
              33: "#7d4e00", 34: "#0969da", 35: "#8250df", 36: "#1b7c83", 90: "#59636e"},
}

# From the middle of the cell: up, down, left and right.
LINES = {"─": "lr", "│": "ud", "┬": "lrd", "┴": "lru", "├": "udr", "┤": "udl", "┼": "udlr"}
CORNERS = {"╭": (1, 1), "╮": (-1, 1), "╰": (1, -1), "╯": (-1, -1)}


def number(value):
    return f"{value:.2f}".rstrip("0").rstrip(".")


def shape(char, column, row):
    """The path of a line character, or None for one that is text."""
    x, y = PAD + (column + 0.5) * CELL, PAD + (row + 0.5) * LINE
    half, tall = CELL / 2, LINE / 2
    if char in LINES:
        ends = {"u": (x, y - tall), "d": (x, y + tall), "l": (x - half, y), "r": (x + half, y)}
        return "".join(f"M{number(x)} {number(y)}L{number(ends[e][0])} {number(ends[e][1])}" for e in LINES[char])
    if char in CORNERS:
        right, down = CORNERS[char]
        return (f"M{number(x)} {number(y + down * tall)}V{number(y + down * half)}"
                f"Q{number(x)} {number(y)} {number(x + right * half)} {number(y)}")
    if char == "▶":
        return (f"M{number(x - half)} {number(y)}H{number(x + 3)}M{number(x - 1)} {number(y - 4)}"
                f"L{number(x + 3)} {number(y)}L{number(x - 1)} {number(y + 4)}")
    if char == "·":
        return f"M{number(x)} {number(y)}h0"
    return None


def cells(line):
    """The characters of a line with their styles: a color, bold, dimmed, italic and underlined."""
    style = {}
    for part in re.split(r"(\x1b\[[\d;]*m)", line):
        if not part.startswith("\x1b"):
            yield from ((char, dict(style)) for char in part)
            continue
        for code in [int(c or 0) for c in part[2:-1].split(";")]:
            if code == 0:
                style = {}
            elif code in (1, 2, 3, 4):
                style[code] = True
            elif code == 39:
                style.pop("color", None)
            elif 31 <= code <= 36 or code == 90:
                style["color"] = code
            else:
                sys.exit(f"error: no picture for the escape code {code}")


def draw(name, text, theme):
    colors = THEMES[theme]
    lines = text.strip("\n").split("\n")
    width, height = 2 * PAD + COLUMNS * CELL, 2 * PAD + len(lines) * LINE
    title = escape(re.sub(r"\x1b\[[\d;]*m", "", next(l for l in lines if "×" in l or "⚠" in l)).strip(" ×⚠"))
    words, paths = [], {}
    for row, line in enumerate(lines):
        row_cells = list(cells(line))
        if len(row_cells) > COLUMNS:
            sys.exit(f"error: {name}: a line has more than {COLUMNS} columns: {line!r}")
        column = 0
        while column < len(row_cells):
            char, style = row_cells[column]
            fill = colors[style["color"]] if "color" in style else colors["dim" if 2 in style else "text"]
            path = shape(char, column, row)
            if char == " " or path:
                if path:
                    paths.setdefault((fill, char == "·"), []).append(path)
                column += 1
                continue
            end = column
            while end < len(row_cells) and row_cells[end][1] == style and row_cells[end][0] != " " and not shape(
                    row_cells[end][0], 0, 0):
                end += 1
            word = "".join(c for c, _ in row_cells[column:end])
            attributes = "".join(value for key, value in ((1, ' font-weight="bold"'), (3, ' font-style="italic"'),
                                                          (4, ' text-decoration="underline"')) if key in style)
            words.append(f'<text x="{number(PAD + column * CELL)}" y="{number(PAD + row * LINE + 15)}" fill="{fill}"'
                         f' textLength="{number(len(word) * CELL)}"{attributes}>{escape(word)}'
                         f'{chr(0xFE0E) if word == "⚠" else ""}</text>')
            column = end
    drawn = [f'<path d="{"".join(d)}" stroke="{fill}"{dot * ' stroke-width="2.4"'}/>'
             for (fill, dot), d in paths.items()]
    return "\n".join([
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {number(width)} {number(height)}" role="img" aria-labelledby="t">',
        f'<title id="t">{title}</title>',
        f'<rect x="0.5" y="0.5" width="{number(width - 1)}" height="{number(height - 1)}" rx="8" fill="{colors["back"]}"'
        f' stroke="{colors["frame"]}"/>',
        '<g fill="none" stroke-width="1.4" stroke-linecap="round">', *drawn, "</g>",
        f'<g font-family="ui-monospace,SFMono-Regular,Menlo,Consolas,\'DejaVu Sans Mono\',monospace" font-size="{FONT}">',
        *words, "</g>", "</svg>", ""])


def main():
    if sys.argv[1:] not in ([], ["--check"]):
        sys.exit(__doc__)
    text = (ROOT / "examples/expected/showcase.txt").read_text(encoding="utf-8")
    parts = re.split(r"^== (\w+)\n", text, flags=re.M)[1:]
    assets = ROOT / "docs/assets"
    pictures = {assets / f"showcase-{name}-{theme}.svg": draw(name, body, theme)
                for name, body in zip(parts[::2], parts[1::2]) for theme in THEMES}
    present = set(assets.glob("showcase-*.svg"))
    if sys.argv[1:]:
        old = [p.name for p, svg in pictures.items() if p not in present or p.read_text(encoding="utf-8") != svg]
        old += [p.name for p in present - pictures.keys()]
        if old:
            sys.exit(f"error: not up to date, run scripts/gen-showcase.py: {', '.join(sorted(old))}")
        return
    for path, svg in pictures.items():
        path.write_text(svg, encoding="utf-8")


main()
