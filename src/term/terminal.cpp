/**
 * @file terminal.cpp
 * @brief The rules of supports-color 3.0.2, supports-unicode 3.0.0, supports-hyperlinks 3.1.0 and
 * is_ci 1.2.0, rule for rule. LICENSE-third-party has their licenses.
 */
#include "terminal.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <system_error>

#include "../unicode/text.hpp"

namespace miette::term {
namespace {

/** @brief The columns of a terminal nothing is known about. */
constexpr std::size_t default_width = 80;

/** @brief Whether the variable is set, to anything. */
bool is_set(const Environment& environment, const char* name) { return environment(name).has_value(); }

/** @brief Whether the variable is set to `value`. */
bool is(const Environment& environment, const char* name, std::string_view value) { return environment(name) == value; }

/** @brief Whether the variable is set and not `0`. */
bool is_on(const Environment& environment, const char* name) { return environment(name).value_or("0") != "0"; }

/** @brief Whether the variable is set to one of `values`. */
template <std::size_t N>
bool is_any(const Environment& environment, const char* name, const std::array<std::string_view, N>& values) {
    const std::optional<std::string> value = environment(name);
    return value.has_value() && std::ranges::find(values, *value) != values.end();
}

/** @brief A decimal number, as Rust's `str::parse::<usize>` reads it. */
std::optional<std::size_t> parse_number(std::string_view text) {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
    }
    std::size_t number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc() || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return number;
}

/** @brief The level the environment asks for, whatever the terminal is; 0 when it doesn't ask. */
std::size_t forced_color(const Environment& environment) {
    if (const std::optional<std::string> force = environment("FORCE_COLOR")) {
        if (*force == "true" || force->empty()) {
            return 1;
        }
        return *force == "false" ? 0 : std::min<std::size_t>(parse_number(*force).value_or(1), 3);
    }
    return is_on(environment, "CLICOLOR_FORCE") ? 1 : 0;
}

/** @brief Whether `TERM` is of a terminal with colors, when nothing says how many. */
bool has_color_term(const std::optional<std::string>& term, bool is_windows) {
    if (is_windows) {
        // TERM isn't usually set there, and Cygwin's terminal has escape codes of its own.
        return !term.has_value() || (*term != "dumb" && *term != "cygwin");
    }
    return term.has_value() && *term != "dumb";
}

} // namespace

bool no_color(const Environment& environment) { return is_on(environment, "NO_COLOR"); }

bool is_ci(const Environment& environment) {
    constexpr std::array<std::string_view, 3> ci_values{"true", "1", "woodpecker"};
    constexpr std::array ci_variables{
        "CI_NAME",
        "GITHUB_ACTION",
        "GITLAB_CI",
        "NETLIFY",
        "TRAVIS",
        "CODEBUILD_SRC_DIR",
        "BUILDER_OUTPUT",
        "GITLAB_DEPLOYMENT",
        "NOW_GITHUB_DEPLOYMENT",
        "NOW_BUILDER",
        "BITBUCKET_DEPLOYMENT",
        "GERRIT_PROJECT",
        "SYSTEM_TEAMFOUNDATIONCOLLECTIONURI",
        "BITRISE_IO",
        "BUDDY_WORKSPACE_ID",
        "BUILDKITE",
        "CIRRUS_CI",
        "APPVEYOR",
        "CIRCLECI",
        "SEMAPHORE",
        "DRONE",
        "DSARI",
        "TDDIUM",
        "STRIDER",
        "TASKCLUSTER_ROOT_URL",
        "JENKINS_URL",
        "bamboo.buildKey",
        "GO_PIPELINE_NAME",
        "HUDSON_URL",
        "WERCKER",
        "MAGNUM",
        "NEVERCODE",
        "RENDER",
        "SAIL_CI",
        "SHIPPABLE",
    };
    return is_any(environment, "CI", ci_values) ||
           environment("NODE").value_or("").ends_with("//heroku/node/bin/node") ||
           std::ranges::any_of(ci_variables, [&](const char* name) { return is_set(environment, name); });
}

ColorLevel color_level(const Environment& environment, const Console& console) {
    if (console.is_terminal && !console.has_escapes) {
        return ColorLevel::None;
    }
    if (const std::size_t forced = forced_color(environment); forced > 0) {
        return static_cast<ColorLevel>(forced);
    }
    const std::optional<std::string> term = environment("TERM");
    if (no_color(environment) || term == "dumb" ||
        !(console.is_terminal || is_on(environment, "IGNORE_IS_TERMINAL"))) {
        return ColorLevel::None;
    }
    const auto term_ends_with = [&term](std::string_view end) { return term.has_value() && term->ends_with(end); };
    constexpr std::array<std::string_view, 2> true_color{"truecolor", "24bit"};
    if (is_any(environment, "COLORTERM", true_color) || term_ends_with("direct") || term_ends_with("truecolor") ||
        is(environment, "TERM_PROGRAM", "iTerm.app")) {
        return ColorLevel::TrueColor;
    }
    if (is(environment, "TERM_PROGRAM", "Apple_Terminal") || term_ends_with("256") || term_ends_with("256color")) {
        return ColorLevel::Ansi256;
    }
    if (is_set(environment, "COLORTERM") || has_color_term(term, console.is_windows) ||
        is_on(environment, "CLICOLOR") || is_ci(environment)) {
        return ColorLevel::Basic;
    }
    return ColorLevel::None;
}

bool has_unicode(const Environment& environment, const Console& console) {
    if (!console.is_terminal) {
        return true;
    }
    if (console.is_windows) {
        constexpr std::array<std::string_view, 2> terms{"xterm-256color", "alacritty"};
        return console.is_utf8 || is_set(environment, "CI") || is_set(environment, "WT_SESSION") ||
               is(environment, "ConEmuTask", "{cmd:Cmder}") || is(environment, "TERM_PROGRAM", "vscode") ||
               is_any(environment, "TERM", terms);
    }
    if (is(environment, "TERM", "linux")) {
        return false; // the kernel's console has few characters
    }
    std::string locale;
    for (const char* name : {"LC_ALL", "LC_CTYPE", "LANG"}) {
        if (std::optional<std::string> value = environment(name)) {
            locale = *std::move(value);
            break;
        }
    }
    std::ranges::transform(locale, locale.begin(),
                           [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    return locale.ends_with("UTF8") || locale.ends_with("UTF-8");
}

bool has_hyperlinks(const Environment& environment, const Console& console) {
    if (console.is_terminal && !console.has_escapes) {
        return false;
    }
    if (std::optional<std::string> force = environment("FORCE_HYPERLINK")) {
        force->erase(0, force->find_first_not_of(" \t\n\v\f\r"));
        return unicode::trim_end(*force) != "0";
    }
    if (!console.is_terminal) {
        return false;
    }
    constexpr std::array<std::string_view, 6> programs{"Hyper",   "iTerm.app", "terminology",
                                                       "WezTerm", "vscode",    "ghostty"};
    constexpr std::array<std::string_view, 3> terms{"xterm-kitty", "alacritty", "alacritty-direct"};
    // VTE is the terminal of GNOME and others; 5000 is version 0.50.
    return is_set(environment, "DOMTERM") ||
           parse_number(environment("VTE_VERSION").value_or("")).value_or(0) >= 5000 ||
           is_any(environment, "TERM_PROGRAM", programs) || is_any(environment, "TERM", terms) ||
           is(environment, "COLORTERM", "xfce4-terminal") || is_set(environment, "WT_SESSION") ||
           is_set(environment, "KONSOLE_VERSION");
}

std::size_t width(const Environment& environment, std::size_t console_width) {
    if (console_width > 0) {
        return console_width;
    }
    const std::size_t columns = parse_number(environment("COLUMNS").value_or("")).value_or(0);
    return columns > 0 ? columns : default_width;
}

std::u16string to_utf16(std::string_view text) {
    std::u16string units;
    units.reserve(text.size());
    for (std::size_t offset = 0; offset < text.size();) {
        const unicode::Decoded d = unicode::decode(text, offset);
        if (d.c < 0x10000) {
            units += static_cast<char16_t>(d.c);
        } else {
            units += static_cast<char16_t>(0xD800 + ((d.c - 0x10000) >> 10));
            units += static_cast<char16_t>(0xDC00 + ((d.c - 0x10000) & 0x3FF));
        }
        offset += d.size;
    }
    return units;
}

} // namespace miette::term
