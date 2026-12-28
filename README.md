# miette

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/banner-dark.svg">
  <img alt="miette: C++20 diagnostics that show you where" src="docs/assets/banner-light.svg" width="640">
</picture>

Diagnostic library for C++20 in the spirit of Rust's [miette](https://docs.rs/miette): errors that
carry a message, a code, a severity, help, a URL, the source code they are about and labelled spans
in it.

Diagnostics can be defined, built, returned as a `Report` and printed, and look like those of Rust's miette 7.6, byte for
byte.

```cpp
#include <miette/miette.hpp>

// Any type with a message() is a diagnostic. The other parts are optional.
struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";
    static constexpr std::string_view help = "quote it: version = \"1.0\"";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    std::string message() const { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

const std::string text = "name = \"demo\"\nversion = 1.0\n";
const BadVersion bad_version{miette::NamedSource("cx.toml", text), {text.find("1.0"), 3}};
```

Printed by the example `basics`:

```text
cx::manifest::bad_version

  × the version must be a string
   ╭─[cx.toml:2:11]
 1 │ name = "demo"
 2 │ version = 1.0
   ·           ─┬─
   ·            ╰── this is a number
   ╰────
  help: quote it: version = "1.0"
```

## Showcase

What the example `showcase` prints, in the colors of a terminal.

**Labels tell the story.** Each has its own color, and the source code can be highlighted:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/showcase-labels-dark.svg">
  <img alt="An error in server.cpp with three labels: config is declared here, moved here, and used here" src="docs/assets/showcase-labels-light.svg" width="720">
</picture>

**Several files in one report.** The call is in one, the declaration in another:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/showcase-files-dark.svg">
  <img alt="An error with a label in main.cpp, 1 argument, and one in network.hpp, this one is missing" src="docs/assets/showcase-files-light.svg" width="720">
</picture>

**Fixes, shown as a difference.** `apply_fixes` makes the change:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/showcase-fixes-dark.svg">
  <img alt="A warning about the unknown field standrad in cx.toml, with a fix that replaces it with standard" src="docs/assets/showcase-fixes-light.svg" width="720">
</picture>

**Causes, from the outside in.** Every function on the way up can say what it was doing, and the label stays:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/showcase-causes-dark.svg">
  <img alt="An error with two causes: the server did not start, because the configuration could not be read, because port 80800 is out of range" src="docs/assets/showcase-causes-light.svg" width="720">
</picture>

## Features

- **No base class, no macros.** A type with a `message()` is a diagnostic; its code, severity, help,
  URL, source code, labels, related diagnostics and causes are found by name, as functions or data
  members. `diagnostic_traits` does it for types you can't change, and exceptions and `std::error_code`
  are diagnostics already. Examples: `basics`, `defining`.
- **Drawn for the terminal.** Colors, Unicode, links and the width are those the terminal has. There are also sentences for
  screen readers, JSON for other programs, and handlers of your own. Example: `rendering`.
- **Colors for source code,** on request: C, C++, Rust, Python, shell scripts, TOML, YAML and JSON, or a highlighter of your
  own. Example: `highlighting`.
- **Many diagnostics in one run.** `Emitter` counts, sorts and deduplicates the errors and warnings of a compiler or linter, and
  writes them as reports, as lines for editors, as JSON, or as SARIF for GitHub code scanning. Example: `emitter`.
- **Suggested fixes.** A diagnostic can carry the change that solves the problem. It is shown as a difference, and `apply_fixes` makes
  it, for an option `--fix`. Example: `fixes`.
- **Labels in several files,** drawn in one report: "called here", "declared there". Example: `several_files`.
- **Tests of your errors.** Matchers for GoogleMock, and snapshots, in `<miette/testing.hpp>`: see `docs/testing.md`. Example:
  `testing`.
- **Printed by itself.** An error that `main` returns, a failed `unwrap()` and an uncaught exception are printed as reports.
  Examples: `main`, `panic`.
- **Diagnostics built on the spot.** `make_diagnostic("bad {}", x)` with a format string checked at compile
  time, and `with_code`, `with_label` and the like for the other parts; or `report({.code = "..."}, "bad {}", x)`.
- **One error type to return.** `Report` owns a diagnostic of any type in one pointer. Messages can be put on
  top (`wrap_err`) and source code added late (`with_source_code`) without losing the labels, and the
  original can be taken out again. Examples: `config`, `parser`, `reports`.
- **Rust's `?`.** `RESULT_TRY` from [`result`](https://github.com/AKJ7/result) turns diagnostics,
  `result::Error`, error codes, exceptions and anything `std::format` takes into a `Report`. Example:
  `interop`.
- **Source code from anywhere.** Owned, shared or borrowed text, or your own `SourceCode`. Example:
  `source_code`.
- **Annotations instead of members,** like `#[derive(Diagnostic)]`, on compilers with the reflection of C++26. Example: `derive`.
- **Backtraces,** where the standard library has `std::stacktrace`: see `docs/reports.md`.
- **Themes.** miette's characters and styles, ready to change. Example: `themes`.
- **No exceptions and no RTTI required.**
- **Tooling.** Views for GDB, LLDB and Visual Studio, and `import miette;` as a C++20 module (see below).

## Usage

With [cx](https://github.com/AKJ7/cortex), in `cx.toml`:

```toml
[dependencies]
miette = { git = "https://github.com/AKJ7/miette", tag = "v2.0.0" }
```

With CMake 3.23 or newer, in `CMakeLists.txt`:

```cmake
include(FetchContent)
FetchContent_Declare(miette GIT_REPOSITORY https://github.com/AKJ7/miette GIT_TAG v2.0.0)
FetchContent_MakeAvailable(miette)

add_executable(app main.cpp)
target_link_libraries(app PRIVATE miette::miette)
```

The target asks for C++20, and brings `result` along. To use an installed copy, replace the three lines of `FetchContent`:

```cmake
find_package(miette 2.0 CONFIG REQUIRED)
```

This installs one:

```console
$ git clone --branch v2.0.0 https://github.com/AKJ7/miette && cd miette
$ cmake -B build -DCMAKE_BUILD_TYPE=Release -DMIETTE_BUILD_TESTS=OFF
$ cmake --build build
$ cmake --install build --prefix <dir>
```

Configure your project with `-DCMAKE_PREFIX_PATH=<dir>` when that isn't a standard place. `docs/build-systems.md` has the CMake
options, the Conan recipe and the vcpkg port.

Then, in the code:

- Include `<miette/miette.hpp>`, which has everything.
- **Define a diagnostic** as above. Use `static_assert(miette::check_diagnostic<T>())` after the type: it reports parts with a
  type that can't be used. `docs/defining-diagnostics.md` has every way to do it.
- **Return a `miette::Result<T>`**, with `miette::Err(...)` around a diagnostic or a `miette::report`. A function that only
  knows the text gives its labels offsets into it; the caller that knows the file adds it:

  ```cpp
  // Knows the text, but not the file it is from: the labels are offsets.
  miette::Result<std::string> value_of(std::string_view text, std::string_view key) {
      const std::size_t at = text.find(std::string(key) + " = ");
      if (at == std::string_view::npos) {
          return miette::Err(miette::report({.code = "config::missing"}, "`{}` is missing", key));
      }
      const std::size_t start = at + key.size() + 3;
      return miette::Ok(std::string(text.substr(start, text.find('\n', start) - start)));
  }

  // Knows the file, and adds it to whatever went wrong.
  miette::Result<Config> load(const std::string& path) {
      RESULT_TRY_ASSIGN(std::string text, read_file(path)); // a std::error_code becomes a Report
      return parse(text).map_err([&](miette::Report report) {
          return std::move(report)
              .with_source_code(miette::NamedSource(path, text))
              .wrap_err("failed to load `" + path + "`"); // the code and the labels stay
      });
  }
  ```

  `docs/reports.md` has the rest: causes, downcasts, and errors of other libraries.
- **Offsets and lengths are in bytes.** `miette::SourceOffset::from_location(text, line, column)` converts
  from a line and a column.
- **Print a report** with `miette::eprint(report)`, or `std::format("{:#}", report)`. `docs/rendering.md` shows how to change
  what it looks like.
- **Return one from `main`** with `RESULT_MAIN`, which prints it and exits with 1, or with the diagnostic's `exit_code`:

  ```cpp
  // The main function: with the command line, or without parameters.
  miette::Result<> run(std::span<char*> args) {
      RESULT_TRY_ASSIGN(int total, sum(args.size() > 1 ? args[1] : "12 30 4x"));
      std::cout << total << '\n';
      return miette::Ok();
  }
  ```

  ```cpp
  RESULT_MAIN(run)
  ```

  `docs/ending.md` has the rest, and `miette::set_panic_hook()` for panics and uncaught exceptions.
- **Read a diagnostic** through `miette::DiagnosticRef`, a reference to one of any type. Every diagnostic and
  every `Report` converts to it:

  ```cpp
  // A function that takes any diagnostic.
  void log(miette::DiagnosticRef d) { std::cout << d.code().value_or("no code") << ": " << d.message() << '\n'; }
  ```

- Coming from Rust? Read `docs/rust-to-cpp.md`.

## Examples

Run one with `cx run --example <name>`:

| Example | Shows |
| --- | --- |
| `basics` | a diagnostic type, one built on the spot, a function that takes any |
| `defining` | every way to make a type a diagnostic |
| `derive` | a diagnostic from annotations; needs GCC 16 and `--profile cxx26` |
| `parser` | a calculator whose errors point into the expression |
| `config` | `?`, checks, and adding the file's name and context on the way up |
| `reports` | causes, downcasts and locations |
| `related` | several problems at once, and a cause with labels of its own |
| `interop` | error codes, exceptions, strings, `result::Error` and `std::expected` |
| `rendering` | printing, the handlers and their options, and the hook |
| `highlighting` | syntax highlighting, and a highlighter of your own |
| `emitter` | many errors and warnings in one run, and their formats |
| `fixes` | suggested fixes, and applying them |
| `several_files` | labels in several files |
| `showcase` | the pictures above |
| `testing` | matchers for the errors of your program |
| `main` | returning an error from `main`, and its exit status |
| `panic` | `set_panic_hook`: a failed `unwrap()`, and an uncaught exception |
| `source_code` | who owns the text, lines and columns, your own `SourceCode` |
| `themes` | the ready-made themes, and changing one |

## Debuggers and modules

- **Debuggers:** `tools/gdb/miette_printers.py`, `tools/lldb/miette_formatters.py` and `tools/natvis/miette.natvis` show a
  `Report` as `Report("failed to load": "bad version", code = "manifest::bad_version")`, with its diagnostic and source
  code when expanded, and a `SourceSpan` as `[10, 13)`. The message of a type of your own is a function, which a debugger
  doesn't call: its type is shown instead. Load them with `source <path>` in `~/.gdbinit`, with
  `command script import <path>` in `~/.lldbinit`, or by adding the `.natvis` file to a Visual Studio project. `result`
  has views of its own.
- **Modules:** `modules/miette.cppm` is the library as `import miette;`, which exports the module `result` too. It needs
  GCC 15 or Clang 20, or newer. Add it and `modules/result.cppm` of `result` to your build as module interface units (with
  cx, copy both into your package's `src/`). For the macros of
  `result`, such as `RESULT_TRY`, include `<result/macros.hpp>` after the import.

## Performance

A `miette::Result` costs nothing extra as long as nothing goes wrong: it is as fast as a `result::Result` with a
`result::Error`, because both errors are one pointer. Measured with `cx bench` (GCC 15, release profile, x86-64 Linux);
only compare the numbers with each other:

| What | Time |
| --- | --- |
| a call through three functions with `RESULT_TRY_ASSIGN`, no error: `miette::Report` | 3.8 ns |
| the same: `result::Error` | 3.9 ns |
| the same: `std::error_code` | 3.4 ns |
| the same: status codes and an output parameter | 1.9 ns |
| making and destroying a `Report` of a type of your own | 38 ns |
| `miette::report("port {} is out of range", port)` | 121 ns |
| drawing a report with 1 label | 9 µs |
| drawing one with 1,000 labels in 100,000 lines, all of which are shown | 77 ms |

## Building

It needs GCC 13, Clang 17 or MSVC 19.34, or newer (for `<format>`), and [cx](https://github.com/AKJ7/cortex),
which fetches [`result`](https://github.com/AKJ7/result).

```console
$ cx test
$ cx test --profile asan
$ CC=clang CXX=clang++ cx fuzz run render --time 60
$ cx bench
$ scripts/check-headers.sh
$ scripts/check-docs.sh
$ scripts/check-debuggers.sh
$ scripts/check-module.sh
$ scripts/check-consumer.sh
$ scripts/check-cmake.sh --tests
$ scripts/check-upstream.sh
$ scripts/check-sarif.sh
$ scripts/check-semver.sh
$ scripts/check-publish.sh
$ cx doc --open
```

`scripts/check-upstream.sh` runs Rust's miette, and needs Cargo; `scripts/check-sarif.sh` needs Python with `jsonschema`. Neither is
needed for anything else.

The tests of `<miette/derive.hpp>` need GCC 16: `CXX=g++-16 cx test --profile cxx26`. Other compilers skip them.

## Versions

The version number is this library's own; what it prints is that of Rust's miette 7.6. Programs compare reports in their tests, so
the output counts as part of the API:

- A change to what an existing diagnostic looks like, in any of the formats, is a minor release, and is listed under "Changed" in
  the changelog. That includes following a newer miette.
- A patch release changes the output only where it differed from miette's by mistake.

`scripts/check-semver.sh` compares the API and the expected output with the last release. `scripts/release.sh` runs every check, and with `--publish` it publishes the package and tags it.

## License

MIT. Parts are ported from Rust's miette, under the Apache License 2.0: see
`LICENSE-miette`. `LICENSE-third-party` lists what is from other projects.
