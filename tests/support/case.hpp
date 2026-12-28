// Rendering cases: a diagnostic and options in a small text format, so that the same file can be given to Rust's
// miette and to this library. See tests/cases/README.md.
#pragma once

#include <miette/miette.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace test {

/** @brief A diagnostic with whatever parts the case gives it. */
struct CaseDiagnostic {
    std::string text;
    std::optional<std::string> code_text;
    std::optional<std::string> url_text;
    std::optional<std::string> help_text;
    std::optional<miette::Severity> level;
    std::unique_ptr<miette::SourceCode> code_source;
    std::vector<miette::LabeledSpan> spans;
    std::vector<CaseDiagnostic> others;
    std::unique_ptr<CaseDiagnostic> full_cause;
    std::unique_ptr<CaseDiagnostic> plain_cause;

    [[nodiscard]] const std::string& message() const { return text; }
    [[nodiscard]] const std::optional<std::string>& code() const { return code_text; }
    [[nodiscard]] const std::optional<std::string>& url() const { return url_text; }
    [[nodiscard]] const std::optional<std::string>& help() const { return help_text; }
    [[nodiscard]] std::optional<miette::Severity> severity() const { return level; }
    [[nodiscard]] const miette::SourceCode* source_code() const { return code_source.get(); }
    [[nodiscard]] const std::vector<miette::LabeledSpan>& labels() const { return spans; }
    [[nodiscard]] const std::vector<CaseDiagnostic>& related() const { return others; }
    [[nodiscard]] const CaseDiagnostic* diagnostic_source() const { return full_cause.get(); }
    [[nodiscard]] const CaseDiagnostic* source() const { return plain_cause ? plain_cause.get() : full_cause.get(); }
};
static_assert(miette::check_diagnostic<CaseDiagnostic>());

/** @brief A diagnostic, and the options to render it with. */
struct Case {
    CaseDiagnostic diagnostic;
    std::vector<std::pair<std::string, std::string>> options;
};

/** @brief Replaces `\n`, `\r`, `\t`, `\\` and `\xNN`. */
inline std::string unescape(std::string_view text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\') {
            result += text[i];
            continue;
        }
        switch (const char c = text.at(++i)) {
        case 'n':
            result += '\n';
            break;
        case 'r':
            result += '\r';
            break;
        case 't':
            result += '\t';
            break;
        case 'x':
            result += static_cast<char>(std::stoi(std::string(text.substr(i + 1, 2)), nullptr, 16));
            i += 2;
            break;
        default:
            result += c;
        }
    }
    return result;
}

/** @brief Takes the next word from `text`, and the space after it. */
inline std::string_view next_word(std::string_view& text) {
    const std::string_view word = text.substr(0, text.find(' '));
    text.remove_prefix(word.size() < text.size() ? word.size() + 1 : word.size());
    return word;
}

/** @brief Reads a diagnostic up to its `}`, or the end; `rest` is what comes after it. */
inline CaseDiagnostic parse_diagnostic(std::string_view& rest, Case& into) {
    CaseDiagnostic d;
    std::optional<std::string> name;
    std::optional<std::string> source;
    while (!rest.empty()) {
        std::string_view value = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(value.size() < rest.size() ? value.size() + 1 : value.size());
        if (value == "}") {
            break;
        }
        if (value.empty() || value.starts_with('#')) {
            continue;
        }
        const std::string_view key = next_word(value);
        if (key == "message") {
            d.text = unescape(value);
        } else if (key == "code") {
            d.code_text = unescape(value);
        } else if (key == "url") {
            d.url_text = unescape(value);
        } else if (key == "help") {
            d.help_text = unescape(value);
        } else if (key == "severity") {
            d.level = value == "advice"    ? miette::Severity::Advice
                      : value == "warning" ? miette::Severity::Warning
                                           : miette::Severity::Error;
        } else if (key == "name") {
            name = unescape(value);
        } else if (key == "source") {
            source = source.value_or("") + unescape(value);
        } else if (key == "label" || key == "primary" || key == "underline") {
            const std::size_t offset = std::stoull(std::string(next_word(value)));
            const std::size_t length = std::stoull(std::string(next_word(value)));
            auto label = key == "underline" ? std::optional<std::string>() : unescape(value);
            d.spans.push_back(miette::LabeledSpan(std::move(label), offset, length).set_primary(key == "primary"));
        } else if (key == "related") {
            d.others.push_back(parse_diagnostic(rest, into));
        } else if (key == "diagnostic_source") {
            d.full_cause = std::make_unique<CaseDiagnostic>(parse_diagnostic(rest, into));
        } else if (key == "cause") {
            d.plain_cause = std::make_unique<CaseDiagnostic>(parse_diagnostic(rest, into));
        } else {
            into.options.emplace_back(key, value);
        }
    }
    if (source.has_value()) {
        if (name.has_value()) {
            d.code_source = std::make_unique<miette::NamedSource>(*name, *source);
        } else {
            d.code_source = std::make_unique<miette::TextSource>(*source);
        }
    }
    return d;
}

/** @brief Reads a case. */
inline Case parse_case(std::string_view text) {
    Case result;
    result.diagnostic = parse_diagnostic(text, result);
    return result;
}

/** @brief The graphical handler a case asks for: without color and 80 columns wide unless it says otherwise. */
inline miette::GraphicalReportHandler graphical_handler(const Case& c) {
    using miette::GraphicalTheme;
    miette::GraphicalReportHandler handler =
        miette::GraphicalReportHandler(GraphicalTheme::unicode_nocolor()).with_width(80);
    for (const auto& [key, value] : c.options) {
        const bool on = value == "true";
        if (key == "theme") {
            handler = std::move(handler).with_theme(
                value == "unicode" ? GraphicalTheme::unicode()
                : value == "ascii" ? GraphicalTheme::ascii()
                : value == "none"  ? GraphicalTheme::none()
                                   : GraphicalTheme{miette::ThemeCharacters::unicode(), miette::ThemeStyles::rgb()});
        } else if (key == "width") {
            handler = std::move(handler).with_width(std::stoull(value));
        } else if (key == "wrap_lines") {
            handler = std::move(handler).with_wrap_lines(on);
        } else if (key == "break_words") {
            handler = std::move(handler).with_break_words(on);
        } else if (key == "separator") {
            handler = std::move(handler).with_word_separator(miette::WordSeparator::AsciiSpace);
        } else if (key == "splitter") {
            handler = std::move(handler).with_word_splitter(miette::WordSplitter::NoHyphenation);
        } else if (key == "links") {
            handler = std::move(handler).with_links(on);
        } else if (key == "urls") {
            handler = std::move(handler).with_urls(on);
        } else if (key == "link_text") {
            handler = std::move(handler).with_link_display_text(value);
        } else if (key == "footer") {
            handler = std::move(handler).with_footer(value);
        } else if (key == "context_lines") {
            handler = std::move(handler).with_context_lines(std::stoull(value));
        } else if (key == "tab_width") {
            handler = std::move(handler).with_tab_width(std::stoull(value));
        } else if (key == "nested") {
            handler = std::move(handler).with_show_related_as_nested(on);
        } else if (key == "cause_chain") {
            handler = on ? std::move(handler).with_cause_chain() : std::move(handler).without_cause_chain();
        } else if (key == "primary_span_start") {
            handler = on ? std::move(handler).with_primary_span_start() : std::move(handler).without_primary_span_start();
        } else {
            throw std::invalid_argument("unknown option: " + key);
        }
    }
    return handler;
}

/** @brief The narratable handler a case asks for. */
inline miette::NarratableReportHandler narratable_handler(const Case& c) {
    miette::NarratableReportHandler handler;
    for (const auto& [key, value] : c.options) {
        if (key == "footer") {
            handler = std::move(handler).with_footer(value);
        } else if (key == "context_lines") {
            handler = std::move(handler).with_context_lines(std::stoull(value));
        } else if (key == "cause_chain" && value == "false") {
            handler = std::move(handler).without_cause_chain();
        }
    }
    return handler;
}

/** @brief What each handler writes for a case, under a `---- name` line. Escape characters are shown as `\x1b`. */
inline std::string render_all(const Case& c) {
    std::string result;
    const auto add = [&](std::string_view name, const miette::ReportHandler& handler) {
        std::string text;
        handler.debug(c.diagnostic, text);
        result.append("---- ").append(name) += '\n';
        for (const char character : text) {
            if (character == '\x1b') {
                result += "\\x1b";
            } else {
                result += character;
            }
        }
        if (!text.ends_with('\n')) {
            result += '\n';
        }
    };
    add("graphical", graphical_handler(c));
    add("narrated", narratable_handler(c));
    add("json", miette::JsonReportHandler());
    return result;
}

} // namespace test
