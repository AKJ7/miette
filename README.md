# miette

Diagnostic library for C++20 in the spirit of Rust's [miette](https://docs.rs/miette): errors that
carry a message, a code, a severity, help, a URL, the source code they are about and labelled spans
in it.

It is in development. Diagnostics can be defined, built and read; rendering them isn't there yet.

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

MIT. Parts are ported from Rust's miette, under the Apache License 2.0: see `LICENSE-miette`.
