# Printing reports

A report prints itself through its **handler**. The default one looks at the terminal and draws the report like a
compiler does. This page shows how to print, how to change what it looks like, and what else there is. The code is in
`examples/rendering.cpp`.

## Printing

| Expression | Text |
| --- | --- |
| `miette::eprint(report)` | everything, to standard error |
| `miette::render(report)` | everything, as a `std::string` |
| `std::format("{:#}", report)`, or `{:?}` | the same |
| `std::format("{}", report)`, `std::cout << report` | the message |

```cpp
std::cout << report << "\n\n";                  // the message
std::cout << std::format("{:#}", report) << '\n'; // everything
std::cout << miette::render(bad_version) << '\n'; // the same for a diagnostic that isn't in a report
```

```text
cx::manifest::bad_version

  × failed to load the package
  ╰─▶ the version must be a string
   ╭─[cx.toml:3:11]
 1 │ [package]
 2 │ name = "demo"
 3 │ version = 1.0
   ·           ─┬─
   ·            ╰── this is a number
 4 │ standard = 20
   ╰────
  help: quote it: version = "1.0"
```

On Windows, use `eprint`: it makes the console show colors and more than ASCII.

`render` and `eprint` take any diagnostic. `std::format` and `<<` only take a `Report` or a `DiagnosticRef`, so write
`std::format("{:#}", miette::DiagnosticRef(bad_version))` for a type of your own. If every diagnostic could be formatted,
the `result` package would take it for a plain text, and `context` would drop its code and labels.

## Choosing the handler

By default, a report is drawn with the colors, characters, links and width that **standard error** can show, also when
you print it somewhere else. The user can ask for plain sentences instead with the environment variable
`NO_GRAPHICS=1`, and for no color with `NO_COLOR=1`.

`set_hook` changes that for the whole program. It is for `main`, not for libraries: call it once, before the first
report is made. After that it returns an `InstallError`.

```cpp
// Once, before the first report. Without it, the terminal and the environment decide about everything.
const auto installed = miette::set_hook([](miette::DiagnosticRef) {
    return std::make_unique<miette::MietteHandler>(
        miette::MietteHandlerOpts().color(false).unicode(true).width(80).context_lines(2).build());
});
```

What you don't set in `MietteHandlerOpts` still depends on the terminal:

| Option | Default |
| --- | --- |
| `color(bool)`, `unicode(bool)`, `terminal_links(bool)`, `width(n)` | what the terminal can show |
| `rgb_colors(RgbColors)` | `Never`: the 16 colors of the user's terminal theme |
| `graphical_theme(theme)` | follows from the options above |
| `context_lines(n)` | 1 line of source around the labels |
| `tab_width(n)` | 4 |
| `with_cause_chain()`, `without_cause_chain()` | with |
| `show_related_errors_as_siblings()`, `show_related_errors_as_nested()` | siblings: after the report |
| `wrap_lines(bool)`, `break_words(bool)`, `word_separator(...)`, `word_splitter(...)` | texts are wrapped, wherever Unicode allows it |
| `footer(text)` | none |
| `with_syntax_highlighting(highlighter)`, `without_syntax_highlighting()` | without; see [below](#syntax-highlighting) |
| `force_graphical(bool)`, `force_narrated(bool)` | `NO_GRAPHICS` decides |

A report asks the hook when it is made, and keeps its handler: `report.handler()`.

## The handlers

A handler can also be used directly, whatever the hook is:

```cpp
std::string out;
miette::GraphicalReportHandler(miette::GraphicalTheme::none()).with_width(60).render_report(out, bad_version);
```

| Handler | Writes |
| --- | --- |
| `MietteHandler` | one of the next two; the default |
| `GraphicalReportHandler` | a drawing, with the options given to it; it doesn't ask the terminal |
| `NarratableReportHandler` | sentences, for screen readers |
| `JsonReportHandler` | one JSON object, for other programs |
| `DebugReportHandler` | the parts on one line, for logs |

`NarratableReportHandler`:

```text
failed to load the package
    Diagnostic severity: error
Begin snippet for cx.toml starting at line 2, column 1

snippet line 2: name = "demo"
snippet line 3: version = 1.0
    label at line 3, columns 11 to 13: this is a number
snippet line 4: standard = 20
diagnostic help: quote it: version = "1.0"
diagnostic code: cx::manifest::bad_version
```

`JsonReportHandler`, with offsets and lengths in bytes:

```text
{"message": "the version must be a string","code": "cx::manifest::bad_version","severity": "error","causes": [],"help": "quote it: version = \"1.0\"","filename": "cx.toml","labels": [{"label": "this is a number","span": {"offset": 34,"length": 3}}],"related": []}
```

## Syntax highlighting

`SyntaxHighlighter` colors the source code in drawn reports. It knows C, C++, Rust, Python, shell scripts, TOML, YAML and JSON:

```cpp
// For the whole program, in main. Without color, there is no highlighting either.
const auto installed = miette::set_hook([](miette::DiagnosticRef) {
    return std::make_unique<miette::MietteHandler>(
        miette::MietteHandlerOpts().with_syntax_highlighting(miette::SyntaxHighlighter()).build());
});
```

The language is the one given to `NamedSource::with_language`; or else the extension of the name decides, or a `#!` in the first
line. Source code in another language stays as it is, and so do underlines and the texts of labels. The colors are the 16 of
the user's terminal theme:

```cpp
// The same with a color of your own.
miette::SyntaxStyles styles = miette::SyntaxStyles::ansi();
styles.comment = {.italic = true};
print(miette::GraphicalReportHandler(theme).with_syntax_highlighting(miette::SyntaxHighlighter(styles)), d);
```

It recognizes words, comments and strings, not grammar, and only sees the lines that are shown. When these start inside a string
of several lines, their colors can be wrong.

For another language, or a real parser, derive from `miette::Highlighter`. It gets each snippet, and returns the parts of each line to
paint:

```cpp
// A highlighter of your own: it paints numbers. The state is made for each snippet, and sees its lines in order.
class Numbers final : public miette::Highlighter {
public:
    std::unique_ptr<miette::HighlighterState> start_highlighter_state(const miette::SpanContents&) const override {
        return std::make_unique<State>();
    }
```

The rest of it is in `examples/highlighting.cpp`.

## Many diagnostics

A compiler or a linter finds many problems in one run. `miette::Emitter`, from `<miette/emitter.hpp>`, prints them as they come, and
at the end how many there were:

```cpp
miette::Result<> check_all(miette::EmitterOpts options) {
    miette::Emitter emitter(std::move(options));
    lint(emitter, "a.toml", "x = = 1\n");
    lint(emitter, "b.toml", "y =\t2\n");
    return emitter.finish(); // prints the summary; an error if there was one
}
```

`emit` takes a report or any diagnostic, and can be called by several threads. The formats are `Human`, which is what reports look
like; `Json`, one object per line; `Sarif`, for [other tools](#sarif); and `Short`, which editors find errors in:

```text
a.toml:1:3: error[lint::equals]: `=` twice
b.toml:1:4: warning[lint::tab]: a tab
error: aborting due to 1 previous error; 1 warning emitted
```

| Option | Default |
| --- | --- |
| `max_errors(n)` | no limit; when it is reached, `emit` returns false and prints nothing more, and the summary is `stopped after 20 errors, the limit` |
| `format(format)` | `Format::Human` |
| `deduplicate(bool)` | on: a diagnostic that says the same about the same place is printed once. In sources without a name, that is the same text around the label |
| `sorted(bool)` | off; when on, `finish` prints everything, by source name and offset |
| `deny_warnings(bool)` | off; when on, `finish` also fails when there were only warnings |
| `tool(name, version)` | the name and the version of the program in SARIF: `miette`, and none |
| `output(function)` | standard error |

`finish` fails with an `EmittedErrors`. When `main` returns it, `RESULT_MAIN` exits with 1 and doesn't print the summary again.
Rust's miette has no emitter.

### SARIF

[SARIF](https://docs.oasis-open.org/sarif/sarif/v2.1.0/sarif-v2.1.0.html) 2.1.0 is the JSON format in which analysis tools report to
others. GitHub code scanning shows it on pull requests, and editors have viewers for it.

```cpp
const auto sarif =
    check_all(miette::EmitterOpts().format(miette::Format::Sarif).tool("mylint", "1.2.0").output(print));
```

It is one document, which `finish` writes. The primary label, or else the first, is the place of a result; the other labels and the
related diagnostics are its related places; and fixes are included unless they are `maybe_incorrect()`.

The name of the source has to be **a path from the root of the repository**, such as `src/main.cpp`, for GitHub to find the file. A
diagnostic without a named source has no place, and GitHub doesn't show those.

### Fixing the files

`take_fixes` returns the [suggested fixes](defining-diagnostics.md#suggested-fixes) of what was emitted, for each file. An option
`--fix` applies them:

```cpp
// With --fix. A real program reads each file, and writes it.
for (const miette::SourceFixes& file : emitter.take_fixes()) {
    const miette::FixedText fixed = miette::apply_compatible_fixes(text, file.fixes);
    std::cout << "fixed " << fixed.applied << " problems in " << file.source << ":\n\n" << fixed.text;
}
```

Of two fixes that change the same place, the first is applied and the other is in `fixed.skipped`; checking the new text again finds
what is left. `apply_fixes` applies all of them or none, and returns a `FixError` when they overlap. Both leave out what is
`maybe_incorrect()`, unless they are given `FixLevel::All`. `examples/fixes.cpp` has the whole program.

## A handler of your own

Derive from `ReportHandler`. `debug` writes everything; `display` writes the message, and has a default:

```cpp
// A handler of your own: one line per diagnostic, as editors like it.
class OneLine final : public miette::ReportHandler {
public:
    void debug(miette::DiagnosticRef d, std::string& out) const override {
        out += d.code().value_or("error") + ": " + d.message() + '\n';
    }
};
```

## Compared with Rust's miette

For the same diagnostic and options, the drawing, the sentences and the JSON are those of miette 7.6, byte for byte;
the tests compare them. The exceptions are inputs miette can't handle well:

- **Source code that isn't UTF-8**, or a context that starts inside a character: miette's underlines are too far left, and its
  sentences panic. Here they line up, and bytes that aren't UTF-8 are shown as `�`.
- **A label outside the source:** the drawing says so, as in miette. The sentences do too, where miette prints nothing at all.
- **Control characters and URLs in JSON** are escaped, so the output is always JSON.
- **Diagnostics that refer to each other in a circle** are shown once, and no more than 16 inside each other.
- `DebugReportHandler` always has a severity, writes `caused by` like the diagnostic itself, and doesn't have miette's note about
  the `fancy` feature.
