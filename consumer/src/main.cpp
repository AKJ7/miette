// Defines a diagnostic, returns it through functions, and prints it: what most programs do with miette.

#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/emitter.hpp>
#include <miette/miette.hpp>

namespace {

struct BadVersion {
    static constexpr std::string_view code = "consumer::bad_version";
    static constexpr std::string_view help = "quote it: version = \"1.0\"";

    miette::Label<"this is a number"> span;
    std::vector<miette::LabeledSpan> labels() const { return {span}; }

    [[nodiscard]] static std::string message() { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

miette::Result<std::string> version_of(const std::string& manifest) {
    const std::size_t at = manifest.find("version = ");
    if (at == std::string::npos) {
        return miette::Err(miette::report({.code = "consumer::no_version"}, "there is no version"));
    }
    const std::size_t start = at + std::string_view("version = ").size();
    if (manifest[start] != '"') {
        return miette::Err(BadVersion{{start, manifest.find('\n', start) - start}});
    }
    return miette::Ok(manifest.substr(start + 1, manifest.find('"', start + 1) - start - 1));
}

miette::Result<std::string> load(const std::string& name, const std::string& manifest) {
    RESULT_TRY_ASSIGN(std::string version, version_of(manifest).map_err([&](miette::Report report) {
        return std::move(report).with_source_code(miette::NamedSource(name, manifest)).wrap_err("failed to load " + name);
    }));
    return miette::Ok(std::move(version));
}

} // namespace

int main() {
    // The same on every terminal.
    const auto installed = miette::set_hook([](miette::DiagnosticRef) {
        return std::make_unique<miette::MietteHandler>(miette::MietteHandlerOpts()
                                                           .color(false)
                                                           .unicode(false)
                                                           .terminal_links(false)
                                                           .width(80)
                                                           .force_graphical(true)
                                                           .build());
    });
    if (installed.is_err()) {
        return 1;
    }

    miette::Emitter emitter(miette::EmitterOpts().output([](std::string_view text) { std::cout << text; }));
    const std::vector<std::pair<std::string, std::string>> manifests{
        {"good.toml", "version = \"2.1\"\n"}, {"bad.toml", "name = \"demo\"\nversion = 1.0\n"}, {"empty.toml", ""}};
    for (const auto& [name, manifest] : manifests) {
        miette::Result<std::string> version = load(name, manifest);
        if (version.is_ok()) {
            std::cout << name << ": " << *version << "\n\n";
        } else {
            emitter.emit(std::move(version).unwrap_err());
        }
    }
    return emitter.finish().is_err() ? 0 : 1; // two of them are wrong
}
