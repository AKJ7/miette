// The ways to make a diagnostic: member functions, data members, labels, traits, a base class and the
// builder.
//
//   cx run --example defining

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

// --- member functions: for parts that depend on the values ----------------------------------------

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

// --- data members: for parts that are always the same ---------------------------------------------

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

// --- labels made at run time ----------------------------------------------------------------------

struct TypeMismatch {
    miette::NamedSource src;
    miette::SourceSpan value;
    std::string expected;
    std::string found;

    std::string message() const { return "wrong type"; }
    std::vector<miette::LabeledSpan> labels() const {
        return {miette::LabeledSpan::at(value, "expected " + expected + ", found " + found)};
    }
};
static_assert(miette::check_diagnostic<TypeMismatch>());

// --- a class hierarchy ----------------------------------------------------------------------------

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

} // namespace

// --- a type of someone else -----------------------------------------------------------------------

namespace lib {

struct ParseError {
    int line;
    const char* text;
};

} // namespace lib

template <>
struct miette::diagnostic_traits<lib::ParseError> {
    static std::string message(const lib::ParseError& e) { return e.text; }
    static std::string_view code(const lib::ParseError&) { return "lib::parse"; }
    static std::string help(const lib::ParseError& e) { return "look at line " + std::to_string(e.line); }
};

int main() {
    example::print(UnknownKey{"prot", "port"});

    const std::string text = "port = 80\nhost = \"a\"\nport = \"81\"\n";
    const miette::NamedSource source("app.toml", text);
    example::print(DuplicateKey{"port", source, {0, 4}, {text.rfind("port"), 4}});
    example::print(TypeMismatch{source, {text.find("\"81\""), 4}, "a number", "a string"});

    const std::unique_ptr<miette::DiagnosticBase> error = std::make_unique<MissingReturn>();
    example::print(*error);

    example::print(lib::ParseError{3, "expected a value"});

    const auto built = miette::MietteDiagnostic("the port is out of range")
                           .with_code("config::port")
                           .with_severity(miette::Severity::Error)
                           .with_help("use a port from 1 to 65535")
                           .with_source_code(source)
                           .with_label(miette::LabeledSpan::at({7, 2}, "this one"));
    example::print(built);
}
