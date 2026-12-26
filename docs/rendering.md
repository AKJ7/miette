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
