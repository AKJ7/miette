// Panics and uncaught exceptions, printed as reports. This program ends with one.
//
//   cx run --example panic

#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

#include <miette/miette.hpp>

namespace {

miette::Result<int> port_of(const std::string& name) {
    static const std::map<std::string, int> ports{{"http", 80}, {"ssh", 22}};
    const auto it = ports.find(name);
    if (it == ports.end()) {
        return miette::Err(miette::report({.code = "ports::unknown", .help = "add it to the table"},
                                          "there is no port for `{}`", name));
    }
    return miette::Ok(it->second);
}

// The same output on every terminal, for the documentation. A program doesn't need this.
const auto hook = miette::set_hook([](miette::DiagnosticRef) {
    return std::make_unique<miette::MietteHandler>(
        miette::MietteHandlerOpts().color(false).unicode(true).width(160).force_graphical(true).build());
});

} // namespace

int main() {
    miette::set_panic_hook();

    // A panic is printed even when the exception it throws is caught.
    try {
        std::cout << port_of("smtp").unwrap() << '\n';
    } catch (const result::BadResultAccess&) {
        std::cout << "going on" << std::endl;
    }

    // Nothing catches this one.
    throw std::runtime_error("the disk is full");
}
