# Rust's `miette` in C++: the reference

Every public item of Rust's miette 7.6, its C++ spelling, and where the two differ.

## The rules that apply everywhere

- **A trait is a concept.** There is no `dyn Diagnostic` to implement: a type is a diagnostic when it has the
  members. `DiagnosticRef` is `&dyn Diagnostic`, and is passed by value.
- **Derive needs C++26.** Without it, the attributes of `#[derive(Diagnostic)]` are members, see [below](#derivediagnostic).
- **`self` is `&&`.** Functions that consume a value need a temporary or `std::move`:
  `std::move(report).wrap_err("...")`.
- **`?` is `RESULT_TRY_ASSIGN` and `RESULT_TRY_VOID`,** and on GCC and Clang the expression `RESULT_TRY`, from the
  `result` package.
- **Format strings** are `std::format`'s, checked at compile time: `"bad {}", x`, not `"bad {x}"`.
- **Text is bytes.** Offsets and lengths are in bytes, as in Rust, but a `std::string` may hold something other than UTF-8.

## Diagnostics

| Rust | C++ | Notes |
| --- | --- | --- |
| `Diagnostic` | the concept `miette::diagnostic` | `diagnostic_traits<T>` for types you can't change; `DiagnosticBase` if you want virtual functions |
| `&dyn Diagnostic` | `DiagnosticRef` | `related()` is `for_each_related(f)`; `severity()` is `Severity::Error` when there is none |
| `Severity` | same | `Advice < Warning < Error` |
| `MietteDiagnostic` | same | `with_source_code` is an addition |
| `diagnostic!(code = "c", "bad {x}")` | `make_diagnostic("bad {}", x).with_code("c")` | |
| `LabeledSpan` | same | same functions |
| `#[label("text")]` | `Label<"text">`, listed in `labels()` | |

## Source code

| Rust | C++ | Notes |
| --- | --- | --- |
| `SourceSpan`, `SourceOffset` | same | `(start, len).into()` is `{start, len}`; `(a..b).into()` is `SourceSpan::range(a, b)` |
| `SourceOffset::from_location` | same | line and column from 1 |
| `SourceOffset::from_current_location` | same | |
| `SourceCode` | same, an abstract class | text converts to `TextSource`, which owns, shares or borrows it |
| `SpanContents`, `MietteSpanContents` | same | |
| `NamedSource` | same | not a template: it holds any source. The name comes first, as in Rust |
| `MietteError` | same | |

## Reports

| Rust | C++ | Notes |
| --- | --- | --- |
| `Report`, `Error` | same | one pointer; can't be copied, as in Rust |
| `Result<T>` | `miette::Result<T>` | `result::Result<T, Report>`; `Result<()>` is `Result<>` |
| `Report::new(d)`, `d.into()` | `Report(d)`, or the implicit conversion | |
| `Report::msg(m)` | same | |
| `miette!("bad {x}")` | `miette::report("bad {}", x)` | with options: `miette::report({.code = "c"}, "bad {}", x)` |
| `bail!`, `ensure!` | `return miette::Err(miette::report(...));` | for `ensure!`, in an `if` |
| `wrap_err`, `wrap_err_with`, `context`, `with_context` | same | on a `Result`: the members `context` and `with_context`, or `miette::wrap_err(r, "...")`; see [the difference](reports.md#context) |
| `with_source_code` | same | on a `Result`: `r.map_err(...)` |
| `is`, `downcast`, `downcast_ref`, `downcast_mut` | same | |
| `chain`, `root_cause` | same | `chain()` gives `DiagnosticRef`s and goes forward only |
| `into_diagnostic()` | `r.map_err(miette::into_diagnostic)` | `?` does it by itself. The code of a `std::error_code` is an addition |

## Themes

| Rust | C++ | Notes |
| --- | --- | --- |
| `GraphicalTheme`, `ThemeCharacters`, `ThemeStyles` | same | `GraphicalTheme::default()` is `GraphicalTheme::detect()` |
| `owo_colors::Style` | `Style` | a plain struct: `{.foreground = AnsiColor::Red, .bold = true}`. `downgraded(level)` is an addition |

## Printing

| Rust | C++ | Notes |
| --- | --- | --- |
| `{:?}` of a `Report` | `std::format("{:?}", report)` or `{:#}`, `miette::render(report)` | see [printing reports](rendering.md) |
| `{}` of a `Report` | `std::format("{}", report)`, `std::cout << report` | there is no format for the messages on one line; `into_result_error()` has it |
| `eprintln!("{:?}", report)` | `miette::eprint(report)` | |
| `ReportHandler` | same, an abstract class | `debug` and `display` append to a string. `track_caller` isn't there: see `Report::location` |
| `set_hook`, `InstallError` | same | the hook is any callable |
| `Report::handler`, `handler_mut` | same | |
| `MietteHandler`, `MietteHandlerOpts` | same | the default handler asks the terminal when it prints, not when the report is made |
| `GraphicalReportHandler::new_themed(theme)` | `GraphicalReportHandler(theme)` | `tab_width` is `with_tab_width`; the other options have the same names |
| `NarratableReportHandler`, `DebugReportHandler` | same | |
| `JSONReportHandler` | `JsonReportHandler`, or the same | |
| `fn main() -> miette::Result<()>` | `RESULT_MAIN(run)` | see [how a program ends](ending.md). A diagnostic can choose the exit status, which is an addition |
| `set_panic_hook` | same | also prints uncaught exceptions |
| `RUST_BACKTRACE` | `MIETTE_BACKTRACE`, or the same | only with [`<miette/backtrace.hpp>`](reports.md#backtraces) |
| `Highlighter`, `HighlighterState`, `BlankHighlighter` | same | `highlight_line` returns `StyledSpan`s, which are ranges of the line |
| `SyntectHighlighter` | `SyntaxHighlighter` | [another highlighter](rendering.md#syntax-highlighting), for fewer languages, and only on request |
| `with_syntax_highlighting`, `without_syntax_highlighting` | same | |
| *nothing* | `Emitter`, `Fix` and `apply_fixes`, `LabeledSpan::in` | additions: [many diagnostics](rendering.md#many-diagnostics), [fixes](defining-diagnostics.md#suggested-fixes), [labels in several files](defining-diagnostics.md#labels-in-several-files). Without them, the output is miette's |
| `textwrap::WordSeparator`, `WordSplitter` | `WordSeparator`, `WordSplitter` | without the custom ones |

## `#[derive(Diagnostic)]`

| Rust | C++ |
| --- | --- |
| `#[error("bad {0}")]` | `std::string message() const` |
| `#[diagnostic(code(a::b))]` | `static constexpr std::string_view code = "a::b";` |
| `#[diagnostic(help("..."))]`, `#[help]` | `help`, a data member or a function |
| `#[diagnostic(url("..."))]` | `url`, a data member or a function |
| `#[diagnostic(severity(Warning))]` | `static constexpr miette::Severity severity = miette::Severity::Warning;` |
| `#[source_code] src: NamedSource<String>` | `miette::NamedSource src;` |
| `#[label("here")] at: SourceSpan` | `miette::Label<"here"> at;`, and `at` in what `labels()` returns |
| `#[label("{text}")]`, `#[label(primary, "...")]` | a `labels()` function; `LabeledSpan::new_primary_with_span` |
| `#[label(collection)]` | a range member, which `labels()` adds to what it returns |
| `#[related] others: Vec<E>` | `const std::vector<E>& related() const` |
| `#[source]`, `#[from]` | a `source()` function; conversions are constructors |
| `#[diagnostic_source]` | a `diagnostic_source()` function |
| `#[diagnostic(transparent)]`, `#[diagnostic(forward(...))]` | functions that call the inner diagnostic's |

With C++26, `<miette/derive.hpp>` has the attributes as [annotations](defining-diagnostics.md#annotations):
`[[=derive::message("bad {name}")]]`, `[[=derive::label("here")]]` and so on. `forward(...)` isn't there.

`Report::new_boxed` isn't ported.
