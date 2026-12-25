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
