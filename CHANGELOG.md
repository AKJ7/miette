# Changelog

## 2.0.0 - 2026-12-28

### Removed

- The macros, and `<miette/macros.hpp>`. Functions do the same:

  | 1.0 | 2.0 |
  | --- | --- |
  | `MIETTE_CHECK_DIAGNOSTIC(T);` | `static_assert(miette::check_diagnostic<T>());` |
  | `MIETTE_LABELS(a, b)` | `std::vector<miette::LabeledSpan> labels() const { return {a, b}; }` |
  | `MIETTE_DIAGNOSTIC(code = "c", "bad {}", x)` | `miette::make_diagnostic("bad {}", x).with_code("c")` |
  | `MIETTE_REPORT(code = "c", "bad {}", x)` | `miette::report({.code = "c"}, "bad {}", x)` |
  | `MIETTE_BAIL(...);` | `return miette::Err(miette::report(...));` |
  | `MIETTE_ENSURE(condition, ...);` | `if (!(condition)) { return miette::Err(miette::report(...)); }` |

  For the macros of `result`, such as `RESULT_TRY`, after `import miette;`, include `<result/macros.hpp>`.

### Added

- `miette::report` with options, `report({.code = ..., .help = ...}, format, args...)`, and with a diagnostic, which records where
  the report is made; `ReportOptions`; and `check_diagnostic<T>()`.
- `EmittedErrors::reached_limit`.
- Without `NDEBUG`, an assertion fails when the text that a `TextSource` borrows was changed after the source remembered its lines.

### Changed

- The summary of an `Emitter` says when `max_errors` was reached: `stopped after 20 errors, the limit`.
- SARIF says which line ends are counted, in `newlineSequences`.

### Fixed

- `Emitter` left out diagnostics that weren't duplicates, and didn't count them: those in different sources without a name, and
  those that differ only in the help, the URL, the fixes, the related diagnostics or the place of a cause.
- `Format::Short`, `Format::Sarif` and `Emitter::take_fixes` include diagnostics that are related to a related one.
- The lines and columns in SARIF are right in text where a `\r` alone ends lines.

## 1.0.0 - 2026-12-28

### Added

- The package: a compiled C++20 library on top of `result`, built with cx.
- `SourceOffset` and `SourceSpan`, positions in bytes; `SourceOffset::from_location` finds the
  offset of a line and column.
- `SourceCode`, what spans are read from, with miette's rules for context lines; `TextSource` for
  owned, shared or borrowed text; `NamedSource`, which adds a name and a language; `SpanContents`
  and `MietteSpanContents`; and `MietteError`.
- The `diagnostic` concept: any type with a `message()` is a diagnostic, and its code, severity,
  help, URL, source code, labels, related diagnostics and causes are found by name.
  `diagnostic_traits` does the same for types you can't change. Exceptions and `std::error_code`
  are diagnostics. `MIETTE_CHECK_DIAGNOSTIC(T)` reports members with an unusable type.
- `DiagnosticRef`, a reference to a diagnostic of any type, with `downcast_ref` and without RTTI;
  and `DiagnosticBase`, an optional base class with virtual functions.
- `LabeledSpan`, `Label<"text">` and `MIETTE_LABELS`.
- `MietteDiagnostic`, `make_diagnostic(format, args...)` and
  `MIETTE_DIAGNOSTIC(code = ..., help = ..., format, args...)`.
- `Report`, which owns a diagnostic of any type in one pointer, with `wrap_err`, `with_source_code`,
  `chain`, `root_cause` and downcasts to the original; `miette::Result<T>`; and `miette::report`,
  `MIETTE_REPORT`, `MIETTE_BAIL` and `MIETTE_ENSURE`.
- Conversions to `Report`, also in `RESULT_TRY`: from diagnostics, `result::Error`, `std::error_code`
  and error code enums, exceptions, and anything `std::format` takes. `into_diagnostic` for `map_err`
  and `transform_error`; `wrap_err` for results, `std::expected` and optionals; `try_call` for functions
  that throw; and `into_result_error` and `throw_` for the way back.
- `Style`, `Color`, `ThemeCharacters`, `ThemeStyles` and `GraphicalTheme`, with miette's ready-made
  themes.
- `GraphicalReportHandler`, which draws a diagnostic with its causes, labelled source code, help and related
  diagnostics; `NarratableReportHandler`, which describes it in sentences for screen readers; and `JsonReportHandler`. Their
  output is that of miette 7.6 for the same diagnostic and options.
- `ReportHandler`, `set_hook`, `Report::handler`, and `MietteHandler` with `MietteHandlerOpts`: the default handler, which
  chooses colors, characters, links and the width for the terminal.
- Printing: `render`, `eprint`, `std::format` with `{}`, `{:#}` and `{:?}`, and `<<`; and `DebugReportHandler`.
- Errors that `main` returns: `RESULT_MAIN` prints a report, or a diagnostic of any type, and exits with 1 or with the
  diagnostic's `exit_code`, a new optional part.
- `set_panic_hook`, which prints failed `unwrap()`s and uncaught exceptions as reports.
- Syntax highlighting: `Highlighter` and `HighlighterState` for one of your own, `BlankHighlighter`, and `SyntaxHighlighter` for C,
  C++, Rust, Python, shell scripts, TOML, YAML and JSON; `with_syntax_highlighting` and `without_syntax_highlighting` turn it on
  and off. It is off by default.
- `<miette/emitter.hpp>`: `Emitter`, for programs that print many diagnostics. It counts them, stops after `max_errors`, leaves out
  duplicates, sorts, and writes reports, lines for editors or JSON.
- `Format::Sarif`, which writes SARIF 2.1.0 for GitHub code scanning and other viewers, and `EmitterOpts::tool`.
- Suggested fixes: `Fix`, the optional part `fixes()`, and `MietteDiagnostic::with_fix`. They are shown after the help, and are in the
  JSON. `apply_fixes` and `apply_compatible_fixes` change the text, and `Emitter::take_fixes` collects them for an option `--fix`.
- `LabeledSpan::in(source)` puts a label in another source code than the diagnostic's; reports show each file. `SourceCode::identity`
  says which sources are the same.
- `<miette/testing.hpp>`, for GoogleTest: the matchers `HasMessage`, `HasCode`, `HasSeverity`, `HasHelp`, `HasUrl`, `HasLabel`,
  `HasLabelOn`, `HasCause` and `HasRelated`, `miette::testing::render`, and `MIETTE_EXPECT_SNAPSHOT`.
- CMake, as an installed package or a subproject, static or shared; a Conan recipe; and a vcpkg port.
- `<miette/backtrace.hpp>`: backtraces after reports, with C++23 and `MIETTE_BACKTRACE=1`; `backtrace(report)`,
  `set_backtrace_style` and `ReportHandler::set_backtrace`.
- `<miette/derive.hpp>`: diagnostics from annotations, like Rust's `#[derive(Diagnostic)]`, on compilers with the reflection of
  C++26.
- `modules/miette.cppm`, the library as a C++20 module, `import miette;`; and `<miette/macros.hpp>`, the macros alone, to
  include after the import.
- Views for debuggers in `tools/`: GDB, LLDB and Visual Studio show reports, diagnostics, labels and spans.
- Guides in `docs/`: defining diagnostics, returning reports, printing them, how a program ends, and a reference for
  people who know Rust's miette. Examples, run with `cx run --example <name>`.
- The message of `unwrap()` and `expect()` on a `miette::Result` has the whole report, as in Rust, and not only its message.
  So does the text of a `miette::Result` that `result` prints.
- Reports with many labels in long source code are printed much faster: 1,000 labels in 100,000 lines take a tenth of a
  second, not five. A `TextSource` of borrowed text now remembers where its lines are, so the text mustn't change.
- The code of a `std::error_code` is `<category>::<value>`, such as `generic::2`; it had a single colon.
- `DiagnosticRef::downcast_ref` and `Report::downcast` find a type that a shared library and a program both know, also on Windows.
- It compiles with Visual Studio without warnings, and no longer crashes that compiler.
- With Visual Studio, keeping the exception of `unwrap_or_throw()` on a `miette::Result`, as `std::current_exception()` and
  `try_call` do, no longer destroys the report twice. So such an exception is printed when nothing catches it.
- `related()` can return an optional range in C++26 too, where `std::optional` is itself a range.
