// A program that uses the whole public API a little, without a test framework, for
// scripts/check-headers.sh to build in configurations the test suite doesn't have.

#include <miette/miette.hpp>

#include <cstdio>
#include <stdexcept>
#include <string>

namespace {

struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";

    miette::NamedSource src;
    miette::Label<"this is a number"> span;
    MIETTE_LABELS(span)

    [[nodiscard]] std::string message() const { return "the version must be a string"; }
};
MIETTE_CHECK_DIAGNOSTIC(BadVersion);

bool check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "failed: %s\n", what);
    }
    return ok;
}

} // namespace

int main() {
    const BadVersion bad{miette::NamedSource("cx.toml", std::string("name = 1\nversion = 1.0\n")), {19, 3}};
    const miette::DiagnosticRef d = bad;
    const auto contents = d.source_code()->read_span(d.labels().at(0).inner(), 0, 0);
    const auto built = MIETTE_DIAGNOSTIC(code = "parse::eof", help = "add a `]`", "unexpected end after `{}`", "key");
    const std::runtime_error exception("boom");

    bool ok = check(d.code() == "cx::manifest::bad_version", "code");
    ok &= check(contents.is_ok() && contents.unwrap()->data() == "1.0" && contents.unwrap()->line() == 1, "read_span");
    ok &= check(d.source_code()->read_span({90, 1}, 1, 1).is_err(), "out of bounds");
    ok &= check(d.downcast_ref<BadVersion>() == &bad && !d.is<miette::MietteDiagnostic>(), "downcast");
    ok &= check(miette::DiagnosticRef(built).message() == "unexpected end after `key`", "MIETTE_DIAGNOSTIC");
    ok &= check(miette::DiagnosticRef(exception).message() == "boom", "exception");
    return ok ? 0 : 1;
}
