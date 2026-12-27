//! Renders the cases of tests/cases/ with Rust's miette, and writes each file with the output that miette has for it.
//!
//!     upstream-cases <directory with cases> <directory to write to>
//!
//! The format of the files is described in tests/cases/README.md. A comment such as `# narrated: this library's output; miette
//! panics` keeps that part of a file as it is.

use std::error::Error;
use std::fmt;
use std::path::Path;

use miette::{
    Diagnostic, GraphicalReportHandler, GraphicalTheme, JSONReportHandler, LabeledSpan, NamedSource,
    NarratableReportHandler, Severity, SourceCode, ThemeCharacters, ThemeStyles,
};

const PARTS: [&str; 3] = ["graphical", "narrated", "json"];

/// A diagnostic with whatever parts the case gives it.
#[derive(Default)]
struct Case {
    message: String,
    code: Option<String>,
    url: Option<String>,
    help: Option<String>,
    severity: Option<Severity>,
    source_code: Option<Box<dyn SourceCode>>,
    labels: Vec<LabeledSpan>,
    related: Vec<Case>,
    diagnostic_source: Option<Box<Case>>,
    source: Option<Box<Case>>,
}

impl fmt::Display for Case {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.message)
    }
}

impl fmt::Debug for Case {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.message)
    }
}

impl Error for Case {
    fn source(&self) -> Option<&(dyn Error + 'static)> {
        let cause = self.source.as_ref().or(self.diagnostic_source.as_ref());
        cause.map(|cause| cause.as_ref() as &(dyn Error + 'static))
    }
}

impl Diagnostic for Case {
    fn code<'a>(&'a self) -> Option<Box<dyn fmt::Display + 'a>> {
        self.code.as_ref().map(|text| Box::new(text) as Box<dyn fmt::Display>)
    }
    fn severity(&self) -> Option<Severity> {
        self.severity
    }
    fn help<'a>(&'a self) -> Option<Box<dyn fmt::Display + 'a>> {
        self.help.as_ref().map(|text| Box::new(text) as Box<dyn fmt::Display>)
    }
    fn url<'a>(&'a self) -> Option<Box<dyn fmt::Display + 'a>> {
        self.url.as_ref().map(|text| Box::new(text) as Box<dyn fmt::Display>)
    }
    fn source_code(&self) -> Option<&dyn SourceCode> {
        self.source_code.as_deref()
    }
    fn labels(&self) -> Option<Box<dyn Iterator<Item = LabeledSpan> + '_>> {
        if self.labels.is_empty() {
            return None;
        }
        Some(Box::new(self.labels.iter().cloned()))
    }
    fn related<'a>(&'a self) -> Option<Box<dyn Iterator<Item = &'a dyn Diagnostic> + 'a>> {
        if self.related.is_empty() {
            return None;
        }
        Some(Box::new(self.related.iter().map(|case| case as &dyn Diagnostic)))
    }
    fn diagnostic_source(&self) -> Option<&dyn Diagnostic> {
        self.diagnostic_source.as_deref().map(|case| case as &dyn Diagnostic)
    }
}

/// Replaces `\n`, `\r`, `\t`, `\\` and `\xNN`.
fn unescape(text: &str) -> Vec<u8> {
    let mut result = Vec::new();
    let mut bytes = text.bytes();
    while let Some(byte) = bytes.next() {
        if byte != b'\\' {
            result.push(byte);
            continue;
        }
        result.push(match bytes.next().expect("an escape at the end of a value") {
            b'n' => b'\n',
            b'r' => b'\r',
            b't' => b'\t',
            b'x' => {
                let mut digit = || (bytes.next().expect("two digits after \\x") as char).to_digit(16).expect("a digit");
                (digit() * 16 + digit()) as u8
            }
            other => other,
        });
    }
    result
}

fn text(value: &str) -> String {
    String::from_utf8(unescape(value)).expect("only source code can be something other than UTF-8")
}

/// Reads a diagnostic up to its `}`, or the end.
fn parse<'a>(lines: &mut impl Iterator<Item = &'a str>, options: &mut Vec<(&'a str, &'a str)>) -> Case {
    let mut case = Case::default();
    let mut name = None;
    let mut source: Option<Vec<u8>> = None;
    while let Some(line) = lines.next() {
        if line == "}" {
            break;
        }
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let (key, value) = line.split_once(' ').unwrap_or((line, ""));
        match key {
            "message" => case.message = text(value),
            "code" => case.code = Some(text(value)),
            "url" => case.url = Some(text(value)),
            "help" => case.help = Some(text(value)),
            "severity" => {
                case.severity = Some(match value {
                    "advice" => Severity::Advice,
                    "warning" => Severity::Warning,
                    _ => Severity::Error,
                })
            }
            "name" => name = Some(text(value)),
            "source" => source.get_or_insert_with(Vec::new).extend(unescape(value)),
            "label" | "primary" | "underline" => {
                let mut words = value.splitn(3, ' ');
                let mut number = || words.next().and_then(|word| word.parse::<usize>().ok()).expect("a number");
                let span = (number(), number());
                let label = (key != "underline").then(|| text(words.next().unwrap_or("")));
                case.labels.push(match key {
                    "primary" => LabeledSpan::new_primary_with_span(label, span),
                    _ => LabeledSpan::new_with_span(label, span),
                });
            }
            "related" => case.related.push(parse(lines, options)),
            "diagnostic_source" => case.diagnostic_source = Some(Box::new(parse(lines, options))),
            "cause" => case.source = Some(Box::new(parse(lines, options))),
            _ => options.push((key, value)),
        }
    }
    case.source_code = source.map(|source| match name {
        Some(name) => Box::new(NamedSource::new(name, source)) as Box<dyn SourceCode>,
        None => Box::new(source),
    });
    case
}

fn graphical(options: &[(&str, &str)]) -> GraphicalReportHandler {
    let mut handler = GraphicalReportHandler::new_themed(GraphicalTheme::unicode_nocolor()).with_width(80);
    for &(key, value) in options {
        let on = value == "true";
        let number = || value.parse::<usize>().expect("a number");
        handler = match key {
            "theme" => handler.with_theme(match value {
                "unicode" => GraphicalTheme::unicode(),
                "ascii" => GraphicalTheme::ascii(),
                "none" => GraphicalTheme::none(),
                "rgb" => GraphicalTheme { characters: ThemeCharacters::unicode(), styles: ThemeStyles::rgb() },
                _ => panic!("unknown theme: {value}"),
            }),
            "width" => handler.with_width(number()),
            "wrap_lines" => handler.with_wrap_lines(on),
            "break_words" => handler.with_break_words(on),
            "separator" => handler.with_word_separator(textwrap::WordSeparator::AsciiSpace),
            "splitter" => handler.with_word_splitter(textwrap::WordSplitter::NoHyphenation),
            "links" => handler.with_links(on),
            "urls" => handler.with_urls(on),
            "link_text" => handler.with_link_display_text(value),
            "footer" => handler.with_footer(value.to_string()),
            "context_lines" => handler.with_context_lines(number()),
            "tab_width" => handler.tab_width(number()),
            "nested" => handler.with_show_related_as_nested(on),
            "cause_chain" if on => handler.with_cause_chain(),
            "cause_chain" => handler.without_cause_chain(),
            "primary_span_start" if on => handler.with_primary_span_start(),
            "primary_span_start" => handler.without_primary_span_start(),
            _ => panic!("unknown option: {key}"),
        };
    }
    handler
}

fn narratable(options: &[(&str, &str)]) -> NarratableReportHandler {
    let mut handler = NarratableReportHandler::new();
    for &(key, value) in options {
        handler = match key {
            "footer" => handler.with_footer(value.to_string()),
            "context_lines" => handler.with_context_lines(value.parse().expect("a number")),
            "cause_chain" if value == "false" => handler.without_cause_chain(),
            _ => handler,
        };
    }
    handler
}

/// What one of miette's handlers writes.
fn render(part: &str, case: &Case, options: &[(&str, &str)]) -> Result<String, fmt::Error> {
    let mut out = String::new();
    match part {
        "graphical" => graphical(options).render_report(&mut out, case)?,
        "narrated" => narratable(options).render_report(&mut out, case)?,
        _ => JSONReportHandler::new().render_report(&mut out, case)?,
    }
    Ok(out)
}

/// The file with miette's output, except for the parts that a comment names.
fn regenerate(file: &str) -> String {
    let (input, expected) = file.split_at(file.find("---- graphical\n").unwrap_or(file.len()));
    let mut options = Vec::new();
    let case = parse(&mut input.lines(), &mut options);
    let mut result = input.to_string();
    for (i, part) in PARTS.iter().enumerate() {
        let heading = format!("---- {part}\n");
        result += &heading;
        if input.lines().any(|line| line.starts_with(&format!("# {part}: "))) {
            let start = expected.find(&heading).map_or(expected.len(), |at| at + heading.len());
            let rest = &expected[start..];
            let next = PARTS.get(i + 1).and_then(|next| rest.find(&format!("---- {next}\n")));
            result += &rest[..next.unwrap_or(rest.len())];
            continue;
        }
        let output = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| render(part, &case, &options)));
        result += &match output {
            Ok(Ok(text)) => text.replace('\x1b', "\\x1b"),
            Ok(Err(_)) => "(miette fails)".to_string(),
            Err(_) => "(miette panics)".to_string(),
        };
        if !result.ends_with('\n') {
            result.push('\n');
        }
    }
    result
}

fn main() -> Result<(), Box<dyn Error>> {
    let arguments: Vec<String> = std::env::args().collect();
    let [_, from, to] = arguments.as_slice() else {
        return Err("usage: upstream-cases <directory with cases> <directory to write to>".into());
    };
    std::panic::set_hook(Box::new(|_| {})); // a panic is part of the output
    for entry in std::fs::read_dir(from)? {
        let path = entry?.path();
        if path.extension().is_some_and(|extension| extension == "txt") {
            let file = std::fs::read_to_string(&path)?;
            std::fs::write(Path::new(to).join(path.file_name().unwrap_or_default()), regenerate(&file))?;
        }
    }
    Ok(())
}
