// Loading a config: `?`, checks, and what each caller knows added on the way up: the file's name and
// what was being done.
//
//   cx run --example config

#include <charconv>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <system_error>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

struct Config {
    std::string host;
    int port;
};

// Stands in for a file system.
result::Result<std::string, std::error_code> read_file(const std::string& path) {
    static const std::map<std::string, std::string> files{
        {"good.conf", "host = example.org\nport = 8080\n"},
        {"bad.conf", "host = example.org\nport = eighty\n"},
        {"empty.conf", ""},
    };
    if (const auto it = files.find(path); it != files.end()) {
        return result::Ok(it->second);
    }
    return result::Err(std::error_code(2, std::generic_category()));
}

// Knows the text, but not the file it is from: the labels are offsets.
miette::Result<std::string> value_of(std::string_view text, std::string_view key) {
    const std::size_t at = text.find(std::string(key) + " = ");
    if (at == std::string_view::npos) {
        return miette::Err(miette::report({.code = "config::missing"}, "`{}` is missing", key));
    }
    const std::size_t start = at + key.size() + 3;
    return miette::Ok(std::string(text.substr(start, text.find('\n', start) - start)));
}

miette::Result<Config> parse(std::string_view text) {
    RESULT_TRY_ASSIGN(std::string host, value_of(text, "host"));
    RESULT_TRY_ASSIGN(std::string port, value_of(text, "port"));

    int number = 0;
    const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), number);
    if (error != std::errc() || end != port.data() + port.size()) {
        const miette::SourceSpan span(text.find(port), port.size());
        return miette::Err(miette::report({.code = "config::port",
                                           .help = "write it in digits",
                                           .labels = {miette::LabeledSpan::at(span, "not a number")}},
                                          "the port is invalid"));
    }
    return miette::Ok(Config{host, number});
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

} // namespace

int main() {
    for (const char* path : {"good.conf", "bad.conf", "empty.conf", "missing.conf"}) {
        const miette::Result<Config> config = load(path);
        if (config.is_ok()) {
            std::cout << "ok: " << config->host << ':' << config->port << '\n';
        } else {
            example::print(config.error());
        }
    }
}
