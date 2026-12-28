# Returning errors: `Report`

`miette::Report` owns a diagnostic of any type, and `miette::Result<T>` is a `result::Result<T, Report>`. This
page shows how to return, extend and inspect one.

`Report` is one pointer, so nothing is allocated until something goes wrong. It can be moved but not copied. It has
the parts of its diagnostic as members (`report.code()`, `report.labels()`, ...) and converts to
`DiagnosticRef`.

## Making one

- Any diagnostic converts: `return miette::Err(DivisionByZero{...})`.
- `miette::report("port {} is taken", port)` has only a message, `miette::Report::msg(text)` the same for text
  that isn't a format string.
- `miette::report({.code = "net::timeout", .help = "try again"}, "no answer from {}", host)` has other parts too. Name
  those you need of `code`, `severity`, `help`, `url` and `labels`, in this order.
- `miette::report(DivisionByZero{...})` is the conversion, but also records where it is.
- `MIETTE_BAIL(...)` returns a report from the enclosing function, and `MIETTE_ENSURE(condition, ...)` does unless the
  condition holds. The parts are written `name = value`, in any order, before the format string:

```cpp
MIETTE_ENSURE(at != std::string_view::npos, code = "config::missing", "`{}` is missing", key);
```

Inside these two macros the names of the parts are taken, so a variable called `code` or `help` can't be an argument. With
`return miette::Err(miette::report(...))` it can.

`report`, `Report::msg` and the macros record where they are, in `report.location()`. A converted diagnostic has no
location, and `location().line()` is 0.

## Passing it on

`RESULT_TRY_ASSIGN(auto x, f())` and `RESULT_TRY_VOID(f())` are Rust's `?`: they return the error of `f()`
from the enclosing function, as a `Report`. This function calls three others with a different error type each,
and one that throws:

```cpp
// `?` turns each of these errors into a Report.
miette::Result<int> run(std::optional<Step> failing) {
    RESULT_TRY_VOID(connect(failing != Step::Connect));
    RESULT_TRY_VOID(login(failing != Step::Login));
    RESULT_TRY_VOID(query(failing != Step::Query).context("the query failed"));
    return miette::try_call([&] { return decode(failing != Step::Decode); });
}
```

| Error | The report has |
| --- | --- |
| any diagnostic | the diagnostic, whole |
| `result::Error`, `result::BasicError<Kind>` | its messages, as causes of each other; its notes as related diagnostics |
| `std::error_code`, `std::errc` and other error code enums | its message, and `<category>::<value>` as its code |
| `std::exception` and derived | its `what()` |
| strings, and what `std::format` takes | the text |

Without `?`, use `into_diagnostic` in `map_err`, or in `transform_error` of C++23's `std::expected`:

```cpp
const miette::Result<int> mapped = connect(false).map_err(miette::into_diagnostic);
```

## Context

`wrap_err` puts a message on top that says what was being done. The old message becomes the cause; the code, help,
labels and source stay those of the original, so they are shown however often a report is wrapped.

On a `Result`, that is `context`, or `with_context` when the message is expensive to make:

```cpp
miette::Result<int> start() {
    return find("db.sock")
        .context("failed to open the database")
        .with_context([] { return std::string("failed to start"); });
}
```

**Careful:** `context` makes a `Report` only when the error is one, or is a diagnostic that `result` doesn't know. For
exceptions, `std::error_code`, strings and other formattable errors it makes a `result::Error`, which `?` then
turns into a report with the messages but without the code. `miette::wrap_err` always makes a `Report`. It also turns an
empty optional into an error:

```cpp
example::print(miette::wrap_err(login(false), "failed to log in").error());
example::print(miette::wrap_err(std::optional<int>(), "there is no user").error());
```

## Source code added later

A parser knows the text, but often not the file. Let it make labels with offsets into the text and no source, and
add the source where the file is known:

```cpp
return parse(text).map_err([&](miette::Report report) {
    return std::move(report)
        .with_source_code(miette::NamedSource(path, text))
        .wrap_err("failed to load `" + path + "`"); // the code and the labels stay
});
```

```text
config::port

  × failed to load `bad.conf`
  ╰─▶ the port is invalid
   ╭─[bad.conf:2:8]
 1 │ host = example.org
 2 │ port = eighty
   ·        ───┬──
   ·           ╰── not a number
   ╰────
  help: write it in digits
```

A diagnostic that has source code already keeps it. The order of `with_source_code` and `wrap_err` doesn't matter.

## Printing one

`miette::eprint(report)` prints everything about a report, and `std::cout << report` its message. See
[printing reports](rendering.md), and [how a program ends](ending.md) for errors that reach `main`.

## Looking into one

```cpp
// Every message, outermost first.
for (const miette::DiagnosticRef cause : report.chain()) {
    std::cout << cause.message() << '\n';
}
std::cout << "root cause: " << report.root_cause().message() << '\n';

// The original, however often it was wrapped.
if (const NotFound* missing = report.downcast_ref<NotFound>()) {
    std::cout << "create " << missing->name << '\n';
}

// Taking it out gives the report back when it is something else.
miette::Result<NotFound> original = std::move(report).downcast<NotFound>();
```

A downcast needs the exact type the report was made from, not a base of it, and works without RTTI. The original
is kept for every error in the table above. Two aren't found by their own type:

- What a `result::Error` was converted from: `report.downcast_ref<result::Error>()->downcast<T>()`.
- What a function called with `try_call` threw: `report.downcast_ref<std::exception_ptr>()`.

## To other code

```cpp
const miette::Report report = miette::report("the disk is full").wrap_err("failed to save");
const result::Error error = report.into_result_error();
std::cout << error << '\n';
try {
    miette::report("the disk is full").wrap_err("failed to save").throw_();
} catch (const miette::ReportException& e) {
    std::cout << "caught: " << e.what() << '\n';
}
```

A `result::Error` only has the messages, so a report doesn't convert to it by itself. `try_call` gives the report of a
`ReportException` back as it was. `throw_`, `ReportException` and `try_call` don't exist without exceptions.

## Backtraces

A report can tell which calls led to it. This isn't on by default, because it needs `std::stacktrace` from C++23, which not every
standard library has. To turn it on:

1. Build the program with C++23, and include `<miette/backtrace.hpp>` in one of its files. The library itself can stay at C++20.
2. With GCC, link `stdc++exp`: `link-flags = ["-lstdc++exp"]` under `[build]` in `cx.toml`.
3. Set the environment variable `MIETTE_BACKTRACE=1` when you run it, or call
   `miette::set_backtrace_style(miette::BacktraceStyle::Short)`, for example in debug builds only.

The default handler then writes the backtrace after the report, without the functions of `miette` and `result`:

```console
$ MIETTE_BACKTRACE=1 ./app
  × permission denied

Backtrace:
  0: app::read_block(int)
     at src/disk.cpp:12
  1: main
     at src/main.cpp:7
```

`MIETTE_BACKTRACE=full` shows every function. `RUST_BACKTRACE` works too. `miette::backtrace(report)` returns the
`std::stacktrace`, or null. Capturing one takes time for every report that is made, but nothing as long as it is off.

A handler of your own gets it through `ReportHandler::set_backtrace`. The other handlers of this library ignore it, so JSON stays JSON.
Without `std::stacktrace`, the header does nothing, and `MIETTE_HAS_BACKTRACE` is 0.
