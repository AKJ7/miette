// What a Report can do: messages on top, its chain of causes, and getting the original back.
//
//   cx run --example reports

#include <iostream>
#include <string>
#include <utility>

#include <miette/miette.hpp>

namespace {

struct NotFound {
    std::string name;

    std::string message() const { return "`" + name + "` doesn't exist"; }
};

miette::Result<int> find(const std::string& name) { return miette::Err(NotFound{name}); }

miette::Result<int> start() {
    return find("db.sock")
        .context("failed to open the database")
        .with_context([] { return std::string("failed to start"); });
}

} // namespace

int main() {
    miette::Report report = start().unwrap_err();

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
    std::cout << (original.is_ok() ? "was NotFound" : "was something else") << '\n';

    // report() and the macros record where they are.
    const miette::Report made = miette::report("port {} is taken", 80);
    std::cout << made.message() << ", line " << made.location().line() << '\n';
}
