// The miette library as a C++20 module: `import miette;`.
//
// Add this file and modules/result.cppm of the `result` package to your own build as module interface units (with
// cx, copy both into your package's src/; they aren't in the src/ of their packages, so code that only includes
// the headers never needs module support). It exports the module `result` too.
//
// Macros can't be exported, so include <miette/macros.hpp> after the import for MIETTE_LABELS, MIETTE_REPORT and the
// others, and for RESULT_TRY. What the macros use of the standard library has to be included before it:
//
//     #include <source_location> // MIETTE_REPORT, MIETTE_BAIL, MIETTE_ENSURE
//     #include <vector>          // MIETTE_LABELS
//
//     import miette;
//     #include <miette/macros.hpp>
//
// <miette/backtrace.hpp>, <miette/derive.hpp> and <miette/testing.hpp>, which a program asks for on their own, aren't in
// the module.

module;

#include <miette/emitter.hpp>
#include <miette/miette.hpp>

export module miette;

export import result;

export namespace miette {

// source_span.hpp, source_code.hpp, labeled_span.hpp and error.hpp
using miette::Label;
using miette::LabeledSpan;
using miette::MietteError;
using miette::MietteErrorKind;
using miette::MietteSpanContents;
using miette::NamedSource;
using miette::source_code;
using miette::SourceCode;
using miette::SourceIdentity;
using miette::SourceOffset;
using miette::SourceSpan;
using miette::SpanContents;
using miette::TextSource;

// diagnostic.hpp and miette_diagnostic.hpp
using miette::diagnostic;
using miette::diagnostic_traits;
using miette::DiagnosticBase;
using miette::DiagnosticRef;
using miette::make_diagnostic;
using miette::MietteDiagnostic;
using miette::Severity;

// fix.hpp
using miette::apply_compatible_fixes;
using miette::apply_fixes;
using miette::Fix;
using miette::FixedText;
using miette::FixEdit;
using miette::FixError;
using miette::FixErrorKind;
using miette::FixLevel;

// report.hpp and interop.hpp
using miette::Chain;
using miette::Err;
using miette::Error;
using miette::into_diagnostic;
using miette::IntoDiagnostic;
using miette::Ok;
using miette::Report;
using miette::report;
using miette::Result;
using miette::wrap_err;
using miette::wrap_err_with;
#if defined(__cpp_exceptions)
using miette::current_exception_report;
using miette::ReportException;
using miette::try_call;
#endif

// report_handler.hpp, handler.hpp, format.hpp and termination.hpp
using miette::Backtrace;
using miette::backtrace_style;
using miette::BacktraceFrame;
using miette::BacktraceStyle;
using miette::eprint;
using miette::HookFn;
using miette::InstallError;
using miette::MietteHandler;
using miette::MietteHandlerOpts;
using miette::render;
using miette::ReportHandler;
using miette::RgbColors;
using miette::set_backtrace_style;
using miette::set_hook;
using miette::set_panic_hook;

// the renderers: graphical.hpp, narratable.hpp, json.hpp, debug.hpp and word_wrap.hpp
using miette::DebugReportHandler;
using miette::GraphicalReportHandler;
using miette::JSONReportHandler;
using miette::JsonReportHandler;
using miette::NarratableReportHandler;
using miette::WordSeparator;
using miette::WordSplitter;

// theme.hpp and highlighter.hpp
using miette::AnsiColor;
using miette::BlankHighlighter;
using miette::Color;
using miette::ColorLevel;
using miette::GraphicalTheme;
using miette::Highlighter;
using miette::HighlighterState;
using miette::Style;
using miette::StyledSpan;
using miette::SyntaxHighlighter;
using miette::SyntaxStyles;
using miette::ThemeCharacters;
using miette::ThemeStyles;

// emitter.hpp
using miette::EmittedErrors;
using miette::Emitter;
using miette::EmitterOpts;
using miette::Format;
using miette::SourceFixes;

// operators, found by argument-dependent lookup
using miette::operator<<;

} // namespace miette

// What the macros of <miette/macros.hpp> name.
export namespace miette::detail {
using miette::detail::build_diagnostic;
using miette::detail::check_diagnostic;
using miette::detail::collect_labels;
using miette::detail::ignore_unused;
} // namespace miette::detail
export namespace miette::detail::options {
using miette::detail::options::code;
using miette::detail::options::help;
using miette::detail::options::labels;
using miette::detail::options::severity;
using miette::detail::options::url;
} // namespace miette::detail::options
export namespace miette::detail::report_arguments {
using miette::detail::report_arguments::build_diagnostic;
} // namespace miette::detail::report_arguments

// The headers specialize templates of the standard library and of `result` in the global module fragment above. A
// compiler may drop declarations there that the module itself never names, so these aliases name each one, which
// keeps them reachable from the importers.
namespace miette::detail::module_anchors {
using FormatReport = std::formatter<Report, char>;
using FormatRef = std::formatter<DiagnosticRef, char>;
using HashOffset = std::hash<SourceOffset>;
using HashSpan = std::hash<SourceSpan>;
using HashLabel = std::hash<LabeledSpan>;
using TraitsOfErrorCode = diagnostic_traits<std::error_code>;
using ReportFromErrorCode = result::error_from<Report, std::error_code>;
using ReportFromString = result::error_from<Report, std::string>;
using ErrorFromReport = result::error_from<result::Error, Report>;
using ErrorFromRef = result::error_from<result::Error, DiagnosticRef>;
using ContextOfReport = result::detail::context_traits<Report>;
using ContextOfDiagnostic = result::detail::context_traits<MietteDiagnostic>;
using TerminationOfReport = result::termination<Report>;
using TerminationOfDiagnostic = result::termination<MietteDiagnostic>;
} // namespace miette::detail::module_anchors
