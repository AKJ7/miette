# miette

Diagnostic library for C++20 in the spirit of Rust's [miette](https://docs.rs/miette): errors that
carry a message, a code, a severity, help, a URL, the source code they are about and labelled spans
in it.

It is in development. Diagnostics can be defined, built, returned as a `Report` and read; rendering them
isn't there yet.

```cpp
#include <miette/miette.hpp>

// Any type with a message() is a diagnostic. The other parts are optional.
struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";
    static constexpr std::string_view help = "quote it: version = \"1.0\"";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    MIETTE_LABELS(span)

    std::string message() const { return "the version must be a string"; }
};
MIETTE_CHECK_DIAGNOSTIC(BadVersion);

// Or build one on the spot.
auto eof = MIETTE_DIAGNOSTIC(code = "parse::eof", help = "add a `]`",
                             "unexpected end of input after `{}`", key);

// A function that takes any diagnostic.
void print(miette::DiagnosticRef d) {
    std::cerr << d.code().value_or("error") << ": " << d.message() << '\n';
    for (const miette::LabeledSpan& label : d.labels()) { /* ... */ }
}

print(BadVersion{miette::NamedSource("cx.toml", text), {34, 3}});
print(eof);
print(std::runtime_error("exceptions are diagnostics too"));
```

Functions return a `miette::Result<T>`, whose error is a `Report`: one pointer that owns a diagnostic of
any type. `RESULT_TRY` (from [`result`](https://github.com/AKJ7/result)) is Rust's `?`, and turns
diagnostics, `result::Error`, `std::error_code`, exceptions and anything `std::format` takes into one.

```cpp
miette::Result<Manifest> load(const std::filesystem::path& path) {
    RESULT_TRY_ASSIGN(std::string text, read_file(path));   // a std::error_code becomes a Report
    MIETTE_ENSURE(!text.empty(), code = "cx::manifest::empty", "`{}` is empty", path.string());
    return parse(text).map_err([&](miette::Report report) {
        return std::move(report)
            .with_source_code(miette::NamedSource(path.string(), text))
            .wrap_err("failed to load the manifest");       // the code and the labels stay
    });
}

if (auto manifest = load("cx.toml"); manifest.is_err()) {
    const miette::Report& report = manifest.error();
    for (miette::DiagnosticRef cause : report.chain()) { /* ... */ }
    if (const auto* bad = report.downcast_ref<BadVersion>()) { /* ... */ }
}
```

Offsets and lengths are in bytes. `miette::SourceOffset::from_location(text, line, column)` converts
from lines and columns.

## Building

It needs GCC 13, Clang 17 or MSVC 19.34, or newer (for `<format>`), [cx](https://github.com/AKJ7/cortex),
and for now a checkout of [`result`](https://github.com/AKJ7/result) next to this directory.

```console
$ cx test
$ cx test --profile asan
$ scripts/check-headers.sh
```

## License

MIT. Parts are ported from Rust's miette, under the Apache License 2.0: see
`LICENSE-miette`. `LICENSE-third-party` lists what is from other projects.
