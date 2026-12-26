# Changelog

## Unreleased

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
- Guides in `docs/`: defining diagnostics, returning reports, printing them, and a reference for people who know Rust's
  miette. Examples, run with `cx run --example <name>`.

### Changed

- The code of a `std::error_code` is `<category>::<value>`, such as `generic::2`; it had a single colon.
