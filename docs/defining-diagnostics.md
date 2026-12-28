# Defining diagnostics

A diagnostic is any type with a `message()`. Nothing has to be inherited or registered. This page shows the
ways to define one, and when to use which. All of the code is in `examples/defining.cpp`.

| You have | Use |
| --- | --- |
| an error with a name that callers may look for | a type, with [members](#parts-as-members) |
| parts that are always the same | [data members](#parts-that-are-always-the-same) |
| a type you can't change | [`diagnostic_traits`](#types-you-cant-change) |
| a hierarchy of errors with virtual functions | [`DiagnosticBase`](#a-class-hierarchy) |
| a one-off error nobody will look for | [the builder](#without-a-type) |
| a compiler with reflection | [annotations](#annotations) |

## The parts

| Part | Type | Without it |
| --- | --- | --- |
| `message` | text | the type isn't a diagnostic |
| `code` | text | none |
| `severity` | `miette::Severity` | `Severity::Error` |
| `help` | text | none |
| `url` | text | none |
| `source_code` or `src` | a pointer or a reference to a `SourceCode` the diagnostic keeps, or a member that is one | none |
| `labels()` | a range of `LabeledSpan` | none |
| `fixes()` | a range of `Fix`: [suggested fixes](#suggested-fixes) | none |
| `related()` | a range of diagnostics, pointers to them, or reports | none |
| `diagnostic_source()` | a pointer or a reference to the cause, to be shown in full | none |
| `source()` | the same, to be shown as a message only | `diagnostic_source()` |
| `exit_code` | an `int`: the [exit status](ending.md#the-exit-status) of a program that ends with it | none, which means 1 |

A text is a string, or anything `std::format` takes, or a `std::optional` of one. The functions must be `const`.
`message`, `labels`, `fixes`, `related` and the causes must be functions; the others can also be data members, `exit_code` only a
`static` one.

## Parts as members

Use member functions for parts that depend on the values. An empty `std::optional` leaves a part out:

```cpp
struct UnknownKey {
    std::string key;
    std::optional<std::string> similar;

    std::string message() const { return "unknown key `" + key + "`"; }
    std::string_view code() const { return "config::unknown_key"; }
    miette::Severity severity() const { return miette::Severity::Warning; }
    std::optional<std::string> help() const {
        return similar ? std::optional("did you mean `" + *similar + "`?") : std::nullopt;
    }
};
static_assert(miette::check_diagnostic<UnknownKey>());
```

Only the message is required, so a mistake in another part could go unnoticed. `check_diagnostic`
makes a part with an unusable type, or a function that isn't `const`, a compile error that says what is
wrong. It can't find a misspelled name.

## Parts that are always the same

These can be `static constexpr` data members. A label whose text is always the same is a
`miette::Label<"text">`: a span that knows its text. It converts to a `LabeledSpan`, so `labels()` only has to list them:

```cpp
struct DuplicateKey {
    static constexpr std::string_view code = "config::duplicate_key";
    static constexpr std::string_view url = "https://example.org/errors/duplicate_key";

    std::string key;
    miette::NamedSource src;
    miette::Label<"first set here"> first;
    miette::Label<"and again here"> second;
    std::vector<miette::LabeledSpan> labels() const { return {first, second}; }

    std::string message() const { return "`" + key + "` is set twice"; }
};
static_assert(miette::check_diagnostic<DuplicateKey>());
```

```text
config::duplicate_key (https://example.org/errors/duplicate_key)

  × `port` is set twice
   ╭─[app.toml:1:1]
 1 │ port = 80
   · ──┬─
   ·   ╰── first set here
 2 │ host = "a"
 3 │ port = "81"
   · ──┬─
   ·   ╰── and again here
   ╰────
```

The type stays an aggregate, so it can be made with braces. For a label without a text, use
`miette::Label<>`, or `miette::LabeledSpan::underline(span)` for a `SourceSpan`.

## Labels made at run time

When the text of a label depends on the values, `labels()` can put it together:

```cpp
std::string message() const { return "wrong type"; }
std::vector<miette::LabeledSpan> labels() const {
    return {miette::LabeledSpan::at(value, "expected " + expected + ", found " + found)};
}
```

## Source code

Labels are offsets, in bytes, into the diagnostic's source code. `NamedSource` adds a name to it, usually the
file's. The source can be left out where only the text is known, and added later by a caller: see
[reports](reports.md#source-code-added-later).

```cpp
// Owned, shared or borrowed: a std::string is moved in, a string_view must outlive the source.
const std::string text = "let x = 1;\nlet y = x + z;\n";
const miette::NamedSource owned("main.rs", std::string(text));
const miette::NamedSource shared("main.rs", std::make_shared<const std::string>(text));
const miette::NamedSource borrowed("main.rs", std::string_view(text));

// Offsets are in bytes. From a line and a column, both counted from 1:
const auto offset = miette::SourceOffset::from_location(text, 2, 13);
```

A string literal is borrowed too. Borrowed text mustn't change while a source has it, because the source remembers where the lines
of a long text start. A debug build of the library stops with an assertion when it did; make a new source for the new text.

Copies of a source share its text, so many diagnostics can have the same
one. For text that isn't in memory, derive from `miette::SourceCode`: `examples/source_code.cpp` does.

## Labels in several files

A label is in the diagnostic's source code. `in` puts it in another one, such as the file where something is declared:

```cpp
const miette::SourceSpan call(17, 7);
const miette::SourceSpan declaration(5, 7);
example::print(miette::make_diagnostic("`connect` takes 2 arguments, but 1 was given")
                   .with_source_code(program)
                   .with_label(miette::LabeledSpan::at(call, "1 argument"))
                   .and_label(miette::LabeledSpan::at(declaration, "declared here").in(header)));
```

```text
  × `connect` takes 2 arguments, but 1 was given
   ╭─[b.cpp:2:5]
 1 │ int main() {
 2 │     connect(host);
   ·     ───┬───
   ·        ╰── 1 argument
 3 │ }
   ├─[a.hpp:1:6]
 1 │ void connect(std::string host, int port);
   ·      ───┬───
   ·         ╰── declared here
   ╰────
```

The file of the primary label comes first, then the others in the order of their first labels. Two labels are in the same file when
their sources share the text, as copies of a `NamedSource` do, not when the names are equal. Rust's miette has nothing like it.

## Suggested fixes

When the solution is known, say it in a way that a program can apply. Rust's miette only has `help`, a text for people.

```cpp
std::string message() const { return "unknown field `" + field + "`"; }
std::vector<miette::Fix> fixes() const {
    return {miette::Fix("use `" + similar + "`").replace(span, similar)};
}
```

```text
  × unknown field `standrad`
   ╭─[cx.toml:2:1]
 1 │ name = "demo"
 2 │ standrad = 20
   · ────┬───
   ·     ╰── unknown field
 3 │ version = 1.0
   ╰────
  fix: use `standard`
   2 - standrad = 20
   2 + standard = 20
```

A `Fix` has one or more edits, made with `replace`, `insert` and `remove`, which belong together. They are in the diagnostic's own
source code. A `MietteDiagnostic` has `with_fix` and `and_fix`:

```cpp
emitter.emit(miette::make_diagnostic("the version must be a string")
                 .with_source_code(source)
                 .with_label(miette::LabeledSpan::at({version, 3}, "this is a number"))
                 .with_fix(miette::Fix("quote it").insert(version, "\"").insert(version + 3, "\"")));
```

`maybe_incorrect()` marks a guess, which a person has to look at. It is shown as `possible fix:` and not applied by default.
[Many diagnostics](rendering.md#fixing-the-files) shows how to apply them.

## Several problems, and causes

`related()` is for problems that belong together, and `diagnostic_source()` for a cause that is a
diagnostic itself. Both are from `examples/related.cpp`:

```cpp
// The related diagnostics can be of one type, or reports of any type.
struct InvalidForm {
    static constexpr std::string_view code = "form::invalid";
    std::vector<miette::Report> problems;

    std::string message() const { return std::to_string(problems.size()) + " fields are invalid"; }
    const std::vector<miette::Report>& related() const { return problems; }
};

// A cause that is a diagnostic: a renderer shows it in full, with its own source.
struct SubmitFailed {
    InvalidForm cause;

    std::string message() const { return "the form wasn't sent"; }
    const InvalidForm& diagnostic_source() const { return cause; }
};
```

The causes are returned by reference or pointer: the diagnostic must keep them.

## Types you can't change

Specialize `miette::diagnostic_traits` with the parts as static functions. The type's own members are then
ignored:

```cpp
template <>
struct miette::diagnostic_traits<lib::ParseError> {
    static std::string message(const lib::ParseError& e) { return e.text; }
    static std::string_view code(const lib::ParseError&) { return "lib::parse"; }
    static std::string help(const lib::ParseError& e) { return "look at line " + std::to_string(e.line); }
};
```

Exceptions are diagnostics without this, with their `what()`, and so is `std::error_code`, with its message and
a code such as `generic::2`.

## A class hierarchy

If your errors already have virtual functions, `miette::DiagnosticBase` has one for each part, which all but
`message()` have a default. A reference to the base finds the parts of the derived class:

```cpp
class CompilerError : public miette::DiagnosticBase {
public:
    explicit CompilerError(int number) : number_(number) {}
    std::optional<std::string> code() const override { return "C" + std::to_string(number_); }

private:
    int number_;
};

class MissingReturn final : public CompilerError {
public:
    MissingReturn() : CompilerError(4716) {}
    std::string message() const override { return "the function must return a value"; }
};
```

## Without a type

`make_diagnostic` takes a format string that is checked at compile time. The other parts are set with functions:

```cpp
const auto eof = miette::make_diagnostic("unexpected end of input after `{}`", key)
                 .with_code("parse::eof")
                 .with_help("add a `]`");
```

`MietteDiagnostic` is the same with a message that isn't a format string. This one has source code and a label too:

```cpp
const auto built = miette::MietteDiagnostic("the port is out of range")
                       .with_code("config::port")
                       .with_severity(miette::Severity::Error)
                       .with_help("use a port from 1 to 65535")
                       .with_source_code(source)
                       .with_label(miette::LabeledSpan::at({7, 2}, "this one"));
```

## Annotations

With the reflection of C++26, a diagnostic can be written like with Rust's `#[derive(Diagnostic)]`. So far that means GCC 16 with
`-std=c++26 -freflection`. The code is in `examples/derive.cpp`:

```cpp
namespace derive = miette::derive;

struct [[=derive::diagnostic{.code = "manifest::unknown_key",
                             .help = "remove `{key}`, or check the spelling",
                             .url = "https://example.org/errors/{code}",
                             .severity = miette::Severity::Warning}]]
       [[=derive::message("unknown key `{key}`")]] UnknownKey {
    std::string key;
    [[=derive::source_code]] miette::NamedSource src;
    [[=derive::label("not one of the {known} known keys")]] miette::SourceSpan span;
    int known;
};
```

Texts can name members, with the format specs of `std::format`. A name that doesn't exist is a compile error that says so.

- **For members:** `label("...")`, `label()`, `label(primary, "...")`, `source_code`, `related`, `help`, `severity`,
  `diagnostic_source` and `source`. A label can be a span, or an optional or a range of them.
- **For types:** `diagnostic{...}`, `message("...")`, and `transparent` for a type that passes on everything of its only member.
- **The rest is found by name,** as everywhere, but only member functions and `static` data members.
- **A type with only a message** can also be formatted with `std::format`:

  ```cpp
  // Only a message: a plain error, which can be formatted.
  struct [[=derive::message("port {port:05} is taken")]] PortTaken {
      int port;
  };
  ```

The header `<miette/derive.hpp>` isn't part of `<miette/miette.hpp>`. On other compilers it is empty, and `MIETTE_HAS_DERIVE` is 0.
